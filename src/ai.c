/* AI 总结：按 OpenAI 兼容格式调用 chat/completions。
 *
 * 兼容面：
 *   * base_url 指向服务根（如 https://api.openai.com/v1 或本地 mock）；
 *   * 请求 POST {base_url}/chat/completions；
 *   * 请求体为 OpenAI 标准的 model + messages 结构；
 *   * 从 choices[0].message.content 取结果。
 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

static void append_json_string(sb_t *sb, const char *text);

void ai_load_config(ai_config_t *ai, const cfg_t *cfg)
{
    memset(ai, 0, sizeof(*ai));
    snprintf(ai->base_url, sizeof(ai->base_url), "%s",
             config_get(cfg, "ai.base_url", "https://api.openai.com/v1"));
    snprintf(ai->api_key, sizeof(ai->api_key), "%s", config_get(cfg, "ai.api_key", ""));
    snprintf(ai->model, sizeof(ai->model), "%s", config_get(cfg, "ai.model", "gpt-4o-mini"));
    snprintf(ai->prompt, sizeof(ai->prompt), "%s",
             config_get(cfg, "ai.prompt",
                        "用中文把下面这篇文章总结成 3 条要点，每条不超过 40 字，直接给结论。"));
    ai->timeout = (int)config_get_long(cfg, "ai.timeout", 60);
    ai->enabled = ai->api_key[0] != '\0' && ai->base_url[0] != '\0' &&
                  config_get_bool(cfg, "ai.enabled", 1);
}


/* -------------------------------------------------------------------------- */
/* 流式输出（SSE）                                                            */
/* -------------------------------------------------------------------------- */
#ifdef _WIN32
static int ai_stream_windows(const ai_config_t *ai, const char *url, const char *headers,
                             const char *body, ai_delta_cb on_delta, void *user, char *full,
                             size_t full_size, char *error, size_t error_size)
{
    int secure = str_starts(url, "https://") ? 1 : 0;
    const char *host_start = strstr(url, "://");
    if (host_start == NULL) {
        snprintf(error, error_size, "地址不合法");
        return 0;
    }
    host_start += 3;
    const char *path_start = strchr(host_start, '/');
    char host[256];
    if (path_start) {
        size_t host_len = (size_t)(path_start - host_start);
        if (host_len >= sizeof(host)) {
            snprintf(error, error_size, "主机名过长");
            return 0;
        }
        memcpy(host, host_start, host_len);
        host[host_len] = '\0';
    } else {
        snprintf(host, sizeof(host), "%s", host_start);
    }
    const char *path = path_start ? path_start : "/";

    char host_only[256];
    int port = secure ? 443 : 80;
    const char *colon = strrchr(host, ':');
    if (colon != NULL) {
        size_t host_len = (size_t)(colon - host);
        if (host_len < sizeof(host_only)) {
            memcpy(host_only, host, host_len);
            host_only[host_len] = '\0';
            int parsed = atoi(colon + 1);
            if (parsed > 0 && parsed < 65536) {
                port = parsed;
            }
        } else {
            snprintf(host_only, sizeof(host_only), "%s", host);
        }
    } else {
        snprintf(host_only, sizeof(host_only), "%s", host);
    }

    wchar_t host_w[256];
    wchar_t path_w[2048];
    MultiByteToWideChar(CP_UTF8, 0, host_only, -1, host_w, 256);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, path_w, 2048);

    HINTERNET session = WinHttpOpen(L"RSSAggregator/2.2.1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL) {
        snprintf(error, error_size, "无法初始化 HTTP 会话");
        return 0;
    }
    HINTERNET connection = WinHttpConnect(session, host_w, (INTERNET_PORT)port, 0);
    if (connection == NULL) {
        WinHttpCloseHandle(session);
        snprintf(error, error_size, "无法连接 AI 服务");
        return 0;
    }
    HINTERNET request = WinHttpOpenRequest(connection, L"POST", path_w, NULL,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           secure ? WINHTTP_FLAG_SECURE : 0);
    if (request == NULL) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        snprintf(error, error_size, "无法创建请求");
        return 0;
    }

    if (headers && *headers) {
        wchar_t headers_w[2048];
        MultiByteToWideChar(CP_UTF8, 0, headers, -1, headers_w, 2048);
        WinHttpAddRequestHeaders(request, headers_w, (DWORD)-1L,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    int ok = 0;
    DWORD body_len = (DWORD)(body ? strlen(body) : 0);
    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, (LPVOID)body, body_len,
                            body_len, 0) ||
        !WinHttpReceiveResponse(request, NULL)) {
        snprintf(error, error_size, "请求 AI 服务失败");
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return 0;
    }

    DWORD status = 0;
    DWORD status_size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                        WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        /* 错误响应体里通常有 message，读一点用于提示 */
        char chunk[1024];
        DWORD read = 0;
        while (WinHttpReadData(request, chunk, sizeof(chunk) - 1, &read) && read > 0) {
            chunk[read] = '\0';
            char message[256] = "";
            if (json_extract_string(chunk, "message", message, sizeof(message)) && message[0]) {
                snprintf(error, error_size, "%s", message);
                break;
            }
        }
        if (error[0] == '\0') {
            snprintf(error, error_size, "AI 服务返回 HTTP %lu", (unsigned long)status);
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return 0;
    }

    /* 逐块读取并解析 SSE */
    char line[8192];
    size_t line_len = 0;
    size_t written = 0;
    if (full_size) {
        full[0] = '\0';
    }
    ok = 1;

    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available) || available == 0) {
            break;
        }
        char *buffer = (char *)xcalloc(available + 1, 1);
        DWORD read = 0;
        if (!WinHttpReadData(request, buffer, available, &read) || read == 0) {
            free(buffer);
            break;
        }
        for (DWORD i = 0; i < read; i++) {
            char c = buffer[i];
            if (c == '\n') {
                line[line_len] = '\0';
                /* 去掉行尾 \r */
                if (line_len && line[line_len - 1] == '\r') {
                    line[line_len - 1] = '\0';
                }
                if (str_starts(line, "data: ")) {
                    const char *payload = line + 6;
                    if (strcmp(payload, "[DONE]") == 0) {
                        free(buffer);
                        goto finished;
                    }
                    char delta[4096] = "";
                    if (json_extract_string(payload, "content", delta, sizeof(delta)) &&
                        delta[0]) {
                        size_t delta_len = strlen(delta);
                        if (written + delta_len + 1 < full_size) {
                            memcpy(full + written, delta, delta_len);
                            written += delta_len;
                            full[written] = '\0';
                        }
                        if (on_delta) {
                            on_delta(delta, user);
                        }
                    } else if (strstr(payload, "\"error\"") != NULL) {
                        char message[256] = "";
                        json_extract_string(payload, "message", message, sizeof(message));
                        snprintf(error, error_size, "%s",
                                 message[0] ? message : "AI 服务返回错误");
                        ok = 0;
                        free(buffer);
                        goto finished;
                    }
                }
                line_len = 0;
            } else if (line_len + 1 < sizeof(line)) {
                line[line_len++] = c;
            }
        }
        free(buffer);
    }

finished:
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}
#endif

int ai_summarize_stream(const ai_config_t *ai, const char *title, const char *text,
                        ai_delta_cb on_delta, void *user, char *full, size_t full_size,
                        char *error, size_t error_size)
{
    if (full_size) {
        full[0] = '\0';
    }
    if (error_size) {
        error[0] = '\0';
    }
    if (!ai->enabled) {
        snprintf(error, error_size, "AI 未配置（需要 ai.api_key）");
        return 0;
    }

    char url[512];
    snprintf(url, sizeof(url), "%s/chat/completions", ai->base_url);

    char excerpt[3000];
    snprintf(excerpt, sizeof(excerpt), "%s", text ? text : "");
    utf8_truncate(excerpt, 1500);

    sb_t payload;
    sb_init(&payload);
    sb_append(&payload, "{\"model\":");
    append_json_string(&payload, ai->model);
    sb_append(&payload, ",\"stream\":true,\"temperature\":0.3,\"messages\":[{\"role\":\"system\""
                        ",\"content\":");
    append_json_string(&payload, ai->prompt);
    sb_append(&payload, "},{\"role\":\"user\",\"content\":");
    sb_t user_text;
    sb_init(&user_text);
    sb_appendf(&user_text, "标题：%s\n\n正文：%s", title ? title : "", excerpt);
    append_json_string(&payload, user_text.data);
    sb_free(&user_text);
    sb_append(&payload, "}]}");

    char headers[1024];
    snprintf(headers, sizeof(headers),
             "Authorization: Bearer %s\r\nContent-Type: application/json\r\n"
             "Accept: text/event-stream\r\n",
             ai->api_key);

#ifdef _WIN32
    int ok = ai_stream_windows(ai, url, headers, payload.data, on_delta, user, full, full_size,
                               error, error_size);
#else
    (void)url;
    (void)headers;
    (void)on_delta;
    (void)user;
    (void)full;
    (void)full_size;
    snprintf(error, error_size, "当前平台不支持流式请求");
    int ok = 0;
#endif
    sb_free(&payload);
    return ok;
}

/* JSON 字符串转义到 sb */
static void append_json_string(sb_t *sb, const char *text)
{
    sb_append(sb, "\"");
    sb_append_json(sb, text ? text : "");
    sb_append(sb, "\"");
}

int ai_summarize(const ai_config_t *ai, const char *title, const char *text, char *out,
                 size_t out_size, char *error, size_t error_size)
{
    if (out_size) {
        out[0] = '\0';
    }
    if (error_size) {
        error[0] = '\0';
    }
    if (!ai->enabled) {
        snprintf(error, error_size, "AI 未配置（需要 ai.api_key）");
        return 0;
    }

    char url[512];
    snprintf(url, sizeof(url), "%s/chat/completions", ai->base_url);

    /* 控制输入长度，避免把整篇文章塞进上下文 */
    char excerpt[3000];
    snprintf(excerpt, sizeof(excerpt), "%s", text ? text : "");
    utf8_truncate(excerpt, 1500);

    sb_t payload;
    sb_init(&payload);
    sb_append(&payload, "{\"model\":");
    append_json_string(&payload, ai->model);
    sb_append(&payload, ",\"temperature\":0.3,\"messages\":[{\"role\":\"system\",\"content\":");
    append_json_string(&payload, ai->prompt);
    sb_append(&payload, "},{\"role\":\"user\",\"content\":");
    sb_t user;
    sb_init(&user);
    sb_appendf(&user, "标题：%s\n\n正文：%s", title ? title : "", excerpt);
    append_json_string(&payload, user.data);
    sb_free(&user);
    sb_append(&payload, "}]}");

    char headers[1024];
    snprintf(headers, sizeof(headers),
             "Authorization: Bearer %s\r\nContent-Type: application/json\r\n"
             "Accept: application/json\r\n",
             ai->api_key);

    sb_t response;
    sb_init(&response);
    int ok = http_post_json(url, headers, payload.data, &response, 512 * 1024);
    sb_free(&payload);

    if (!ok || response.len == 0) {
        snprintf(error, error_size, "调用 AI 服务失败：%s", url);
        sb_free(&response);
        return 0;
    }

    /* 错误响应优先取 error.message */
    if (strstr(response.data, "\"error\"") != NULL &&
        strstr(response.data, "\"choices\"") == NULL) {
        char message[256] = "";
        if (!json_extract_string(response.data, "message", message, sizeof(message))) {
            snprintf(message, sizeof(message), "服务返回错误");
        }
        snprintf(error, error_size, "%s", message);
        sb_free(&response);
        return 0;
    }

    char content[8192] = "";
    if (!json_extract_string(response.data, "content", content, sizeof(content)) ||
        content[0] == '\0') {
        snprintf(error, error_size, "响应里没有 content 字段");
        sb_free(&response);
        return 0;
    }

    snprintf(out, out_size, "%s", content);
    sb_free(&response);
    return 1;
}
