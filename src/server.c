/* 本地服务：只监听 127.0.0.1，为桌面窗口提供 JSON API 与静态界面。
 *
 * 安全约束：
 *   * 绑定回环地址，不对外暴露；
 *   * 启动时生成随机令牌，API 必须携带（静态资源不校验）；
 *   * 只服务 ui/ 目录内的文件，拒绝路径穿越。
 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
#define CLOSE_SOCKET closesocket
#define INVALID_SOCK INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define CLOSE_SOCKET close
#define INVALID_SOCK (-1)
#endif

#define MAX_REQUEST 65536

typedef struct {
    store_t *store;
    const cfg_t *cfg;
    const ai_config_t *ai;
    char static_dir[512];
    char token[64];
    int port;
} server_ctx_t;

/* -------------------------------------------------------------------------- */
/* 响应                                                                       */
/* -------------------------------------------------------------------------- */
typedef struct {
    int status;
    const char *type;
    sb_t body;
} response_t;

static void respond_json(response_t *res, sb_t *json)
{
    res->status = 200;
    res->type = "application/json; charset=utf-8";
    sb_append_n(&res->body, json->data, json->len);
}

static void respond_text(response_t *res, int status, const char *text)
{
    res->status = status;
    res->type = "text/plain; charset=utf-8";
    sb_append(&res->body, text);
}

/* -------------------------------------------------------------------------- */
/* JSON 读写小工具                                                            */
/* -------------------------------------------------------------------------- */
static int json_get_string(const char *json, const char *key, char *out, size_t out_size)
{
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *found = strstr(json, pattern);
    if (found == NULL) {
        return 0;
    }
    const char *colon = strchr(found + strlen(pattern), ':');
    if (colon == NULL) {
        return 0;
    }
    const char *cursor = colon + 1;
    while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r') {
        cursor++;
    }
    if (*cursor != '"') {
        return 0;
    }
    cursor++;
    size_t written = 0;
    while (*cursor && *cursor != '"' && written + 1 < out_size) {
        if (*cursor == '\\' && cursor[1]) {
            cursor++;
            switch (*cursor) {
            case 'n': out[written++] = '\n'; break;
            case 'r': out[written++] = '\r'; break;
            case 't': out[written++] = '\t'; break;
            case 'u': {
                /* 只处理 BMP 之外的简单情况：保留原样 */
                out[written++] = '?';
                cursor += 4;
                break;
            }
            default: out[written++] = *cursor; break;
            }
            cursor++;
        } else {
            out[written++] = *cursor++;
        }
    }
    out[written] = '\0';
    return 1;
}

static long json_get_long(const char *json, const char *key, long fallback)
{
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *found = strstr(json, pattern);
    if (found == NULL) {
        return fallback;
    }
    const char *colon = strchr(found + strlen(pattern), ':');
    if (colon == NULL) {
        return fallback;
    }
    return atol(colon + 1);
}

/* -------------------------------------------------------------------------- */
/* 查询与请求解析                                                             */
/* -------------------------------------------------------------------------- */
static int query_value(const char *query, const char *key, char *out, size_t out_size)
{
    if (query == NULL || key == NULL) {
        return 0;
    }
    size_t key_len = strlen(key);
    const char *cursor = query;
    while (cursor && *cursor) {
        const char *amp = strchr(cursor, '&');
        size_t pair_len = amp ? (size_t)(amp - cursor) : strlen(cursor);
        if (pair_len > key_len && strncmp(cursor, key, key_len) == 0 && cursor[key_len] == '=') {
            size_t value_len = pair_len - key_len - 1;
            if (value_len >= out_size) {
                value_len = out_size - 1;
            }
            memcpy(out, cursor + key_len + 1, value_len);
            out[value_len] = '\0';
            url_decode_inplace(out);
            return 1;
        }
        cursor = amp ? amp + 1 : NULL;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* 静态文件                                                                   */
/* -------------------------------------------------------------------------- */
static const char *mime_of(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (dot == NULL) return "application/octet-stream";
    if (str_ieq(dot, ".html")) return "text/html; charset=utf-8";
    if (str_ieq(dot, ".css")) return "text/css; charset=utf-8";
    if (str_ieq(dot, ".js")) return "application/javascript; charset=utf-8";
    if (str_ieq(dot, ".json")) return "application/json; charset=utf-8";
    if (str_ieq(dot, ".svg")) return "image/svg+xml";
    if (str_ieq(dot, ".png")) return "image/png";
    return "application/octet-stream";
}

static int serve_static(server_ctx_t *ctx, const char *rel, response_t *res)
{
    if (strstr(rel, "..") || strchr(rel, ':') || rel[0] == '/' || rel[0] == '\\') {
        return 0;
    }
    char full[1024];
    snprintf(full, sizeof(full), "%s/%s", ctx->static_dir, rel);
    size_t size = 0;
    char *content = read_file(full, &size);
    if (content == NULL) {
        return 0;
    }
    res->status = 200;
    res->type = mime_of(rel);
    sb_append_n(&res->body, content, size);
    free(content);
    return 1;
}

/* -------------------------------------------------------------------------- */
/* API                                                                        */
/* -------------------------------------------------------------------------- */
static void api_articles(server_ctx_t *ctx, const char *query, response_t *res)
{
    char view[32] = "";
    char search[256] = "";
    query_value(query, "view", view, sizeof(view));
    query_value(query, "q", search, sizeof(search));

    int unread_only = strcmp(view, "unread") == 0;
    int starred_only = strcmp(view, "starred") == 0;

    sb_t json;
    sb_init(&json);
    sb_append(&json, "{\"items\":[");
    size_t emitted = 0;
    for (size_t i = ctx->store->article_count; i > 0; i--) {
        const article_t *art = &ctx->store->articles[i - 1];
        if (unread_only && art->read) continue;
        if (starred_only && !art->bookmarked) continue;
        if (search[0] && !str_contains(art->title, search) && !str_contains(art->summary, search)) {
            continue;
        }
        if (emitted) {
            sb_append(&json, ",");
        }
        const source_t *src = store_find_source(ctx->store, art->source_id);
        sb_append(&json, "{\"id\":");
        sb_append_long(&json, art->id);
        sb_append(&json, ",\"title\":\"");
        sb_append_json(&json, art->title);
        sb_append(&json, "\",\"link\":\"");
        sb_append_json(&json, art->link);
        sb_append(&json, "\",\"summary\":\"");
        sb_append_json(&json, art->summary);
        sb_append(&json, "\",\"source\":\"");
        sb_append_json(&json, src ? src->name : "");
        sb_appendf(&json, "\",\"published\":%ld,\"read\":%s,\"bookmarked\":%s,\"ai_summary\":\"",
                   art->published, art->read ? "true" : "false",
                   art->bookmarked ? "true" : "false");
        const char *cached = summaries_get(art->id, ctx->ai->model);
        sb_append_json(&json, cached ? cached : "");
        sb_append(&json, "\"}");
        emitted++;
        if (emitted >= 500) {
            break;
        }
    }
    sb_appendf(&json, "],\"total\":%zu}", emitted);
    respond_json(res, &json);
    sb_free(&json);
}

static void api_status(server_ctx_t *ctx, response_t *res, int ai_enabled)
{
    sb_t json;
    sb_init(&json);
    sb_appendf(&json,
               "{\"version\":\"%s\",\"articles\":%zu,\"sources\":%zu,\"unread\":%ld,"
               "\"ai\":%s,\"ai_model\":\"",
               rssagg_version(), ctx->store->article_count, ctx->store->source_count,
               store_count_unread(ctx->store), ai_enabled ? "true" : "false");
    sb_append_json(&json, ai_enabled ? ctx->ai->model : "");
    sb_append(&json, "\"}");
    respond_json(res, &json);
    sb_free(&json);
}

static void api_refresh(server_ctx_t *ctx, response_t *res)
{
    int added = fetch_all_due(ctx->store);
    sb_t json;
    sb_init(&json);
    sb_appendf(&json, "{\"added\":%d}", added);
    respond_json(res, &json);
    sb_free(&json);
}

static void api_mark(server_ctx_t *ctx, const char *body, response_t *res, int bookmark)
{
    long id = json_get_long(body, "id", 0);
    article_t *art = store_find_article(ctx->store, id);
    if (art == NULL) {
        respond_text(res, 404, "{\"error\":\"not found\"}");
        return;
    }
    if (bookmark) {
        art->bookmarked = !art->bookmarked;
    } else {
        art->read = !art->read;
    }
    store_save_articles(ctx->store);
    sb_t json;
    sb_init(&json);
    sb_appendf(&json, "{\"id\":%ld,\"read\":%s,\"bookmarked\":%s}", art->id,
               art->read ? "true" : "false", art->bookmarked ? "true" : "false");
    respond_json(res, &json);
    sb_free(&json);
}

static void api_add_source(server_ctx_t *ctx, const char *body, response_t *res)
{
    char name[200] = "";
    char url[500] = "";
    json_get_string(body, "name", name, sizeof(name));
    json_get_string(body, "url", url, sizeof(url));
    if (name[0] == '\0' || url[0] == '\0') {
        respond_text(res, 400, "{\"error\":\"name and url are required\"}");
        return;
    }
    long id = store_add_source(ctx->store, name, url, "General", 30);
    sb_t json;
    sb_init(&json);
    sb_appendf(&json, "{\"id\":%ld}", id);
    respond_json(res, &json);
    sb_free(&json);
}

static void api_summarize(server_ctx_t *ctx, const char *body, response_t *res, int ai_enabled)
{
    if (!ai_enabled) {
        respond_text(res, 503,
                     "{\"error\":\"AI is not configured. Set ai.base_url, ai.api_key and ai.model "
                     "in config.yaml.\"}");
        return;
    }
    long id = json_get_long(body, "id", 0);
    article_t *art = store_find_article(ctx->store, id);
    if (art == NULL) {
        respond_text(res, 404, "{\"error\":\"article not found\"}");
        return;
    }

    char summary[4096];
    char error[512];
    int ok = ai_summarize(ctx->ai, art->title, art->summary, summary, sizeof(summary), error,
                          sizeof(error));

    sb_t json;
    sb_init(&json);
    if (ok) {
        sb_append(&json, "{\"ok\":true,\"id\":");
        sb_append_long(&json, id);
        sb_append(&json, ",\"summary\":\"");
        sb_append_json(&json, summary);
        sb_append(&json, "\"}");
        respond_json(res, &json);
    } else {
        sb_append(&json, "{\"ok\":false,\"error\":\"");
        sb_append_json(&json, error);
        sb_append(&json, "\"}");
        res->status = 502;
        respond_json(res, &json);
    }
    sb_free(&json);
}

/* -------------------------------------------------------------------------- */
/* 路由                                                                       */
/* -------------------------------------------------------------------------- */
static void handle_request(server_ctx_t *ctx, const char *method, const char *path,
                           const char *query, const char *body, response_t *res, int ai_enabled)
{
    if (strcmp(path, "/healthz") == 0) {
        respond_text(res, 200, "ok");
        return;
    }

    /* 静态资源（含首页） */
    if (str_starts(path, "/api/")) {
        /* 下面是 API，需要令牌 */
        char token[64] = "";
        if (!query_value(query, "token", token, sizeof(token))) {
            snprintf(token, sizeof(token), "%s", "");
        }
        if (ctx->token[0] && strcmp(token, ctx->token) != 0) {
            respond_text(res, 401, "{\"error\":\"unauthorized\"}");
            return;
        }

        if (strcmp(path, "/api/status") == 0) {
            api_status(ctx, res, ai_enabled);
        } else if (strcmp(path, "/api/articles") == 0) {
            api_articles(ctx, query, res);
        } else if (strcmp(path, "/api/refresh") == 0 && strcmp(method, "POST") == 0) {
            api_refresh(ctx, res);
        } else if (strcmp(path, "/api/mark-read") == 0 && strcmp(method, "POST") == 0) {
            api_mark(ctx, body, res, 0);
        } else if (strcmp(path, "/api/bookmark") == 0 && strcmp(method, "POST") == 0) {
            api_mark(ctx, body, res, 1);
        } else if (strcmp(path, "/api/sources") == 0 && strcmp(method, "POST") == 0) {
            api_add_source(ctx, body, res);
        } else if (strcmp(path, "/api/summarize") == 0 && strcmp(method, "POST") == 0) {
            api_summarize(ctx, body, res, ai_enabled);
        } else {
            respond_text(res, 404, "{\"error\":\"no such endpoint\"}");
        }
        return;
    }

    const char *relative = (path[0] == '/') ? path + 1 : path;
    if (relative[0] == '\0') {
        relative = "index.html";
    }
    if (!serve_static(ctx, relative, res)) {
        respond_text(res, 404, "Not found");
    }
}

/* -------------------------------------------------------------------------- */
/* 连接处理                                                                   */
/* -------------------------------------------------------------------------- */
static void send_all(socket_t sock, const char *data, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        int chunk = (int)((len - sent) > 65536 ? 65536 : (len - sent));
        int written = send(sock, data + sent, chunk, 0);
        if (written <= 0) {
            break;
        }
        sent += (size_t)written;
    }
}

static void write_response(socket_t sock, response_t *res)
{
    const char *reason = "OK";
    switch (res->status) {
    case 200: reason = "OK"; break;
    case 302: reason = "Found"; break;
    case 400: reason = "Bad Request"; break;
    case 401: reason = "Unauthorized"; break;
    case 403: reason = "Forbidden"; break;
    case 404: reason = "Not Found"; break;
    case 405: reason = "Method Not Allowed"; break;
    case 413: reason = "Payload Too Large"; break;
    case 500: reason = "Internal Server Error"; break;
    case 502: reason = "Bad Gateway"; break;
    case 503: reason = "Service Unavailable"; break;
    default: break;
    }
    char header[512];
    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
             res->status, reason, res->type ? res->type : "text/plain; charset=utf-8",
             res->body.len);
    send_all(sock, header, strlen(header));
    if (res->body.len) {
        send_all(sock, res->body.data, res->body.len);
    }
}


/* -------------------------------------------------------------------------- */
/* SSE：流式总结                                                              */
/* -------------------------------------------------------------------------- */
static void sse_write(socket_t sock, const char *json)
{
    char frame[8192];
    int written = snprintf(frame, sizeof(frame), "data: %s\n\n", json);
    if (written > 0) {
        send_all(sock, frame, (size_t)written);
    }
}

static void sse_json_error(socket_t sock, const char *message)
{
    sb_t json;
    sb_init(&json);
    sb_append(&json, "{\"error\":\"");
    sb_append_json(&json, message);
    sb_append(&json, "\"}");
    sse_write(sock, json.data);
    sb_free(&json);
}

typedef struct {
    socket_t sock;
} sse_ctx_t;

static int on_delta_sse(const char *delta, void *user)
{
    sse_ctx_t *ctx = (sse_ctx_t *)user;
    sb_t json;
    sb_init(&json);
    sb_append(&json, "{\"delta\":\"");
    sb_append_json(&json, delta);
    sb_append(&json, "\"}");
    sse_write(ctx->sock, json.data);
    sb_free(&json);
    return 1;
}

/* 把缓存结果按 UTF-8 字符切成小片发送，让界面保持同样的「逐字出现」体验 */
static void sse_send_cached(socket_t sock, const char *text)
{
    sse_write(sock, "{\"cached\":true}");
    const char *cursor = text;
    int chunk_chars = 0;
    sb_t chunk;
    sb_init(&chunk);
    while (cursor && *cursor) {
        const char *next = utf8_next(cursor);
        sb_append_n(&chunk, cursor, (size_t)(next - cursor));
        cursor = next;
        chunk_chars++;
        if (chunk_chars >= 24) {
            sb_t json;
            sb_init(&json);
            sb_append(&json, "{\"delta\":\"");
            sb_append_json(&json, chunk.data);
            sb_append(&json, "\"}");
            sse_write(sock, json.data);
            sb_free(&json);
            sb_reserve(&chunk, 1);
            chunk.len = 0;
            chunk.data[0] = '\0';
            chunk_chars = 0;
        }
    }
    if (chunk.len > 0) {
        sb_t json;
        sb_init(&json);
        sb_append(&json, "{\"delta\":\"");
        sb_append_json(&json, chunk.data);
        sb_append(&json, "\"}");
        sse_write(sock, json.data);
        sb_free(&json);
    }
    sb_free(&chunk);
    sse_write(sock, "{\"done\":true}");
}

static void stream_summary(socket_t client, server_ctx_t *ctx, long article_id, int force,
                           int ai_enabled)
{
    static const char *header =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream; charset=utf-8\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: close\r\n"
        "X-Accel-Buffering: no\r\n"
        "\r\n";
    send_all(client, header, strlen(header));

    article_t *article = store_find_article(ctx->store, article_id);
    if (article == NULL) {
        sse_json_error(client, "article not found");
        return;
    }
    if (!ai_enabled) {
        sse_json_error(client, "AI is not configured. Set ai.api_key in config.yaml.");
        return;
    }

    if (!force) {
        const char *cached = summaries_get(article_id, ctx->ai->model);
        if (cached != NULL && cached[0] != '\0') {
            sse_send_cached(client, cached);
            return;
        }
    }

    char full[8192];
    char error[512];
    sse_ctx_t sse;
    sse.sock = client;

    int ok = ai_summarize_stream(ctx->ai, article->title, article->summary, on_delta_sse, &sse,
                                 full, sizeof(full), error, sizeof(error));
    if (ok && full[0] != '\0') {
        summaries_put(article_id, ctx->ai->model, full);
        sse_write(client, "{\"done\":true}");
    } else {
        /* 增量缓存：即使中途失败，也把已经生成的部分留下 */
        if (full[0] != '\0') {
            summaries_put(article_id, ctx->ai->model, full);
        }
        sse_json_error(client, ok ? "AI 没有返回内容" : error);
    }
}

static void handle_client(socket_t client, server_ctx_t *ctx, int ai_enabled)
{
    char buffer[MAX_REQUEST];
    size_t total = 0;
    while (total < sizeof(buffer) - 1) {
        int got = recv(client, buffer + total, (int)(sizeof(buffer) - 1 - total), 0);
        if (got <= 0) {
            break;
        }
        total += (size_t)got;
        buffer[total] = '\0';
        if (strstr(buffer, "\r\n\r\n")) {
            break;
        }
    }
    response_t res;
    memset(&res, 0, sizeof(res));
    sb_init(&res.body);
    res.status = 200;
    res.type = "text/plain; charset=utf-8";

    if (total == 0) {
        sb_free(&res.body);
        return;
    }

    /* 请求行 */
    char *header_end = strstr(buffer, "\r\n\r\n");
    size_t header_len = header_end ? (size_t)(header_end - buffer) + 4 : total;
    char method[8] = "";
    char path[1024] = "";
    char query[1024] = "";
    char *line_end = strstr(buffer, "\r\n");
    if (line_end) {
        *line_end = '\0';
    }
    char *space1 = strchr(buffer, ' ');
    if (space1) {
        *space1 = '\0';
        snprintf(method, sizeof(method), "%s", buffer);
        char *target = space1 + 1;
        char *space2 = strchr(target, ' ');
        if (space2) {
            *space2 = '\0';
        }
        char *question = strchr(target, '?');
        if (question) {
            *question = '\0';
            snprintf(query, sizeof(query), "%s", question + 1);
        }
        snprintf(path, sizeof(path), "%s", target);
    }

    /* 请求体（定长） */
    long content_length = 0;
    char *content = header_end ? header_end + 4 : NULL;
    {
        char *cursor = line_end ? line_end + 2 : NULL;
        while (cursor && *cursor) {
            char *next = strstr(cursor, "\r\n");
            if (next) {
                *next = '\0';
            }
            if (str_starts(cursor, "Content-Length:")) {
                content_length = atol(cursor + strlen("Content-Length:"));
            } else if (str_starts(cursor, "content-length:")) {
                content_length = atol(cursor + strlen("content-length:"));
            }
            cursor = next ? next + 2 : NULL;
        }
    }
    char *body = (char *)xcalloc((size_t)(content_length > 0 ? content_length : 1) + 1, 1);
    if (content && content_length > 0) {
        size_t available = total > header_len ? total - header_len : 0;
        size_t take = available < (size_t)content_length ? available : (size_t)content_length;
        memcpy(body, content, take);
        size_t need = (size_t)content_length - take;
        while (need > 0) {
            int got = recv(client, body + take, (int)need, 0);
            if (got <= 0) {
                break;
            }
            take += (size_t)got;
            need -= (size_t)got;
        }
    }

    /* SSE 路由：直接写 socket，不走普通的「先聚合再发送」流程 */
    if (strcmp(path, "/api/summarize/stream") == 0) {
        char token[64] = "";
        query_value(query, "token", token, sizeof(token));
        if (ctx->token[0] && strcmp(token, ctx->token) != 0) {
            respond_text(&res, 401, "{\"error\":\"unauthorized\"}");
            write_response(client, &res);
            sb_free(&res.body);
            free(body);
            return;
        }
        char id_buf[32] = "";
        long article_id = 0;
        if (query_value(query, "id", id_buf, sizeof(id_buf))) {
            article_id = atol(id_buf);
        }
        char force_buf[8] = "";
        int force = 0;
        if (query_value(query, "force", force_buf, sizeof(force_buf))) {
            force = atoi(force_buf);
        }
        sb_free(&res.body);
        free(body);
        stream_summary(client, ctx, article_id, force, ai_enabled);
        return;
    }

    handle_request(ctx, method, path, query, body, &res, ai_enabled);
    write_response(client, &res);
    sb_free(&res.body);
    free(body);
}

/* -------------------------------------------------------------------------- */
/* 对外入口                                                                   */
/* -------------------------------------------------------------------------- */
static socket_t g_listener = INVALID_SOCK;
static int g_bound_port = 0;

/* 绑定回环地址并按需分配端口，返回 0 表示失败 */
static int server_bind(int requested_port)
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return 0;
    }
#endif
    g_listener = socket(AF_INET, SOCK_STREAM, 0);
    if (g_listener == INVALID_SOCK) {
        return 0;
    }
#ifdef _WIN32
    {
        BOOL exclusive = TRUE;
        setsockopt(g_listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&exclusive,
                   sizeof(exclusive));
    }
#else
    {
        int reuse = 1;
        setsockopt(g_listener, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));
    }
#endif

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* 只监听本机 */
    addr.sin_port = htons((unsigned short)requested_port);

    if (bind(g_listener, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        LOGE("绑定 127.0.0.1:%d 失败", requested_port);
        CLOSE_SOCKET(g_listener);
        g_listener = INVALID_SOCK;
        return 0;
    }
    if (listen(g_listener, 32) != 0) {
        CLOSE_SOCKET(g_listener);
        g_listener = INVALID_SOCK;
        return 0;
    }

    struct sockaddr_in bound;
#ifdef _WIN32
    int bound_len = sizeof(bound);
#else
    socklen_t bound_len = sizeof(bound);
#endif
    getsockname(g_listener, (struct sockaddr *)&bound, &bound_len);
    g_bound_port = ntohs(bound.sin_port);
    return 1;
}

static void server_close(void)
{
    if (g_listener != INVALID_SOCK) {
        CLOSE_SOCKET(g_listener);
        g_listener = INVALID_SOCK;
    }
}

int server_run(store_t *store, const cfg_t *cfg, const ai_config_t *ai, const char *static_dir,
               int port, const char *token, int ai_enabled, volatile int *running)
{
    server_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.store = store;
    ctx.cfg = cfg;
    ctx.ai = ai;
    ctx.port = port;
    snprintf(ctx.static_dir, sizeof(ctx.static_dir), "%s", static_dir);
    snprintf(ctx.token, sizeof(ctx.token), "%s", token ? token : "");

    if (!server_bind(port)) {
        return 0;
    }
    LOGI("本地界面已就绪: http://127.0.0.1:%d/", g_bound_port);

    while (*running) {
        struct sockaddr_in peer;
#ifdef _WIN32
        int peer_len = sizeof(peer);
#else
        socklen_t peer_len = sizeof(peer);
#endif
        socket_t client = accept(g_listener, (struct sockaddr *)&peer, &peer_len);
        if (client == INVALID_SOCK) {
            continue;
        }
        handle_client(client, &ctx, ai_enabled);
        CLOSE_SOCKET(client);
    }
    server_close();
    return 1;
}

int server_bound_port(void)
{
    return g_bound_port;
}
