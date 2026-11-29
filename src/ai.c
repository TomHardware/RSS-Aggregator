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
