/* rssagg —— RSS Aggregator 的 C 实现（v2.2.1 全量重写）
 *
 * 设计取舍：
 *   1. 单进程多线程，一个连接一个线程（个人自托管规模足够）；
 *   2. 数据用 TSV 落盘、内存数组检索，避免引入 SQLite 依赖；
 *   3. HTTP/1.1 极简实现（Connection: close），不追求长连接与分块传输；
 *   4. 视图直接由 C 生成 HTML，静态资源复用仓库里的 static/ 目录；
 *   5. 不依赖任何第三方库，只用到平台 socket / 线程 API。
 */
#ifndef RSSAGG_H
#define RSSAGG_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#ifdef _WIN32
#define PATH_SEP '\\'
#else
#define PATH_SEP '/'
#endif

/* ========================================================================== */
/* 可增长字符串（所有渲染都拼到它上面）                                        */
/* ========================================================================== */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sb_t;

void sb_init(sb_t *sb);
void sb_free(sb_t *sb);
void sb_reserve(sb_t *sb, size_t extra);
void sb_append(sb_t *sb, const char *text);
void sb_append_n(sb_t *sb, const char *text, size_t len);
void sb_appendf(sb_t *sb, const char *fmt, ...);
void sb_append_escaped(sb_t *sb, const char *text);   /* HTML 转义 */
void sb_append_json(sb_t *sb, const char *text);      /* JSON 字符串内容转义 */
void sb_append_long(sb_t *sb, long value);

/* ========================================================================== */
/* 通用工具                                                                   */
/* ========================================================================== */
char *xstrdup(const char *text);
void *xcalloc(size_t count, size_t size);
void *xrealloc(void *ptr, size_t size);
char *trim_inplace(char *text);
int str_ieq(const char *a, const char *b);
int str_starts(const char *text, const char *prefix);
int str_contains(const char *haystack, const char *needle);
int str_ends_with(const char *text, const char *suffix);
long now_epoch(void);
void format_time(long epoch, char *out, size_t out_size);
const char *utf8_next(const char *text);
size_t utf8_length(const char *text);
void utf8_truncate(char *text, size_t max_chars);
int html_unescape_inplace(char *text);
int url_decode_inplace(char *text);
void url_encode_append(sb_t *sb, const char *text);
/* TSV 字段转义（\t \n \\ 与 \r） */
void tsv_escape_append(sb_t *sb, const char *text);
int tsv_unescape_inplace(char *text);
char *read_file(const char *path, size_t *out_size);
int write_file_atomic(const char *path, const char *data, size_t size);
int ensure_dir(const char *path);
int mkdir_p(const char *path);

/* 平台互斥量（Windows 用 CRITICAL_SECTION，其余用 pthread） */
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef CRITICAL_SECTION rss_mutex_t;
#define rss_mutex_init(m) InitializeCriticalSection(m)
#define rss_mutex_lock(m) EnterCriticalSection(m)
#define rss_mutex_unlock(m) LeaveCriticalSection(m)
#define rss_mutex_destroy(m) DeleteCriticalSection(m)
#else
#include <pthread.h>
typedef pthread_mutex_t rss_mutex_t;
#define rss_mutex_init(m) pthread_mutex_init((m), NULL)
#define rss_mutex_lock(m) pthread_mutex_lock(m)
#define rss_mutex_unlock(m) pthread_mutex_unlock(m)
#define rss_mutex_destroy(m) pthread_mutex_destroy(m)
#endif

/* ========================================================================== */
/* 日志                                                                       */
/* ========================================================================== */
typedef enum { LOG_DEBUG = 0, LOG_INFO = 1, LOG_WARN = 2, LOG_ERROR = 3 } log_level_t;

void log_init(const char *file_path, log_level_t level);
void log_close(void);
void log_msg(log_level_t level, const char *fmt, ...);
#define LOGD(...) log_msg(LOG_DEBUG, __VA_ARGS__)
#define LOGI(...) log_msg(LOG_INFO, __VA_ARGS__)
#define LOGW(...) log_msg(LOG_WARN, __VA_ARGS__)
#define LOGE(...) log_msg(LOG_ERROR, __VA_ARGS__)

/* ========================================================================== */
/* 配置（解析现有 config.yaml 的简单子集：key: value + 两级缩进）               */
/* ========================================================================== */
typedef struct {
    char *key;    /* 形如 "server.port" */
    char *value;  /* 去引号后的原始值 */
} cfg_entry_t;

typedef struct {
    cfg_entry_t *entries;
    size_t count;
    size_t cap;
} cfg_t;

int config_load(cfg_t *cfg, const char *path);
void config_free(cfg_t *cfg);
const char *config_get(const cfg_t *cfg, const char *key, const char *fallback);
long config_get_long(const cfg_t *cfg, const char *key, long fallback);
int config_get_bool(const cfg_t *cfg, const char *key, int fallback);

/* ========================================================================== */
/* 数据模型与存储                                                             */
/* ========================================================================== */
#define MAX_TEXT 1024

typedef struct {
    long id;
    char name[200];
    char url[500];
    char category[100];
    int interval;
    int enabled;
    long last_fetched;
} source_t;

typedef struct {
    long id;
    long source_id;
    char title[500];
    char link[1000];
    char summary[2000];
    long published;
    int read;
    int bookmarked;
} article_t;

typedef struct {
    source_t *sources;
    size_t source_count;
    size_t source_cap;
    article_t *articles;
    size_t article_count;
    size_t article_cap;
    long next_source_id;
    long next_article_id;
    char data_dir[512];
    rss_mutex_t lock;
} store_t;

int store_init(store_t *store, const char *data_dir);
void store_free(store_t *store);
int store_load(store_t *store);
int store_save_sources(store_t *store);
int store_save_articles(store_t *store);
source_t *store_find_source(store_t *store, long id);
article_t *store_find_article(store_t *store, long id);
long store_add_source(store_t *store, const char *name, const char *url,
                      const char *category, int interval);
int store_add_article(store_t *store, long source_id, const char *title, const char *link,
                      const char *summary, long published);
long store_mark_all_read(store_t *store, int read);
long store_count_unread(store_t *store);

/* ========================================================================== */
/* HTTP 服务                                                                  */
/* ========================================================================== */
#define HTTP_MAX_HEADERS 32
#define HTTP_MAX_BODY 1048576

typedef struct {
    char method[8];
    char path[1024];       /* 不含查询串 */
    char query[1024];      /* 原始查询串 */
    char host[256];
    char cookie[1024];
    char content_type[128];
    char *body;
    size_t body_len;
} http_request_t;

typedef struct {
    int status;
    const char *content_type;
    sb_t headers;   /* 额外的响应头，每行一个，含 \r\n */
    sb_t body;
} http_response_t;

typedef struct {
    int port;
    char host[64];
    const char *static_dir;
    void *user;
    int running;
} http_server_t;

/* 处理函数：填充响应；返回 0 表示已处理 */
typedef int (*http_handler_t)(void *user, const http_request_t *req, http_response_t *res);

int http_serve(http_server_t *server, http_handler_t handler);
void http_response_init(http_response_t *res, const char *content_type);
void http_response_free(http_response_t *res);
void http_response_text(http_response_t *res, int status, const char *text);
int http_query_get(const char *query, const char *key, char *out, size_t out_size);
int http_serve_static(http_response_t *res, const char *root, const char *rel_path);
void http_response_header(http_response_t *res, const char *line);

/* ========================================================================== */
/* 密码学（纯计算，无 I/O）                                                   */
/* ========================================================================== */
void sha256(const uint8_t *data, size_t len, uint8_t out[32]);
void hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *data, size_t data_len,
                 uint8_t out[32]);
void pbkdf2_sha256(const uint8_t *password, size_t password_len,
                   const uint8_t *salt, size_t salt_len, int iterations,
                   uint8_t *out, size_t out_len);
void hex_encode(const uint8_t *data, size_t len, char *out, size_t out_size);
int hex_decode(const char *text, uint8_t *out, size_t out_size, size_t *out_len);
int constant_time_equal(const uint8_t *a, const uint8_t *b, size_t len);
void random_token(char *out, size_t out_size);

/* ========================================================================== */
/* 检查更新                                                                   */
/* ========================================================================== */
typedef struct {
    char current[64];
    char latest[64];
    char url[512];
    char message[256];
    int has_update;
} update_info_t;

const char *rssagg_version(void);
const char *update_repo_url(void);
int version_compare(const char *left, const char *right);
int update_check(update_info_t *info);

/* ========================================================================== */
/* OPML                                                                       */
/* ========================================================================== */
int opml_import_file(store_t *store, const char *path);
int opml_export_file(store_t *store, const char *path);
void random_bytes(uint8_t *out, size_t len);

/* ========================================================================== */
/* 抓取与解析                                                                 */
/* ========================================================================== */
int http_get_url(const char *url, sb_t *out, int max_bytes);
int http_get_json(const char *url, sb_t *out, int max_bytes);
int http_post_json(const char *url, const char *extra_headers, const char *body,
                   sb_t *out, int max_bytes);
int json_extract_string(const char *json, const char *key, char *out, size_t out_size);
long parse_date(const char *text);
int parse_feed_into(store_t *store, long source_id, const char *content);
int fetch_source(store_t *store, source_t *source);
int fetch_source_by_id(store_t *store, long source_id);
int fetch_all_due(store_t *store);

/* ========================================================================== */
/* 认证                                                                       */
/* ========================================================================== */
typedef struct auth auth_t;

auth_t *auth_create(const cfg_t *cfg);
void auth_destroy(auth_t *auth);
int auth_is_enabled(const auth_t *auth);
const char *auth_username(const auth_t *auth);
int auth_verify_password(const char *stored_hash, const char *plain_password,
                         const char *candidate);
int auth_make_hash(const char *password, int iterations, char *out, size_t out_size);
int auth_create_session(auth_t *auth, char *token, size_t token_size);
int auth_validate(const auth_t *auth, const char *cookie_header);
void auth_destroy_session(auth_t *auth, const char *cookie_header);
/* ========================================================================== */
/* AI 总结（OpenAI 兼容）                                                     */
/* ========================================================================== */
typedef struct {
    char base_url[256];
    char api_key[256];
    char model[128];
    char prompt[1024];
    int timeout;
    int enabled;
} ai_config_t;

void ai_load_config(ai_config_t *ai, const cfg_t *cfg);
typedef int (*ai_delta_cb)(const char *delta, void *user);
int ai_summarize_stream(const ai_config_t *ai, const char *title, const char *text,
                        ai_delta_cb on_delta, void *user, char *full, size_t full_size,
                        char *error, size_t error_size);
int ai_summarize(const ai_config_t *ai, const char *title, const char *text, char *out,
                 size_t out_size, char *error, size_t error_size);

/* ========================================================================== */
/* 摘要缓存                                                                   */
/* ========================================================================== */
void summaries_init(const char *data_dir);
void summaries_free(void);
const char *summaries_get(long article_id, const char *model);
void summaries_put(long article_id, const char *model, const char *text);
size_t summaries_count(void);

/* ========================================================================== */
/* 本地服务（仅回环）                                                         */
/* ========================================================================== */
int server_run(store_t *store, const cfg_t *cfg, const ai_config_t *ai, const char *static_dir,
               int port, const char *token, int ai_enabled, volatile int *running);
int server_bound_port(void);

/* ========================================================================== */
/* 视图                                                                       */
/* ========================================================================== */
typedef struct {
    const char *app_name;
    const char *version;
    const char *lang;        /* zh / en */
    int auth_enabled;
    int unread_total;
    size_t article_total;
} view_ctx_t;

void view_login(sb_t *out, const view_ctx_t *ctx, const char *message);
void view_index(sb_t *out, const view_ctx_t *ctx, store_t *store, const char *search,
                int unread_only, int bookmarked_only, const char *view_key);
void view_reader(sb_t *out, const view_ctx_t *ctx, store_t *store, const article_t *article);
void view_api_status(sb_t *out, store_t *store, const view_ctx_t *ctx);
void view_api_articles(sb_t *out, store_t *store, const char *search, size_t limit);

#endif /* RSSAGG_H */
