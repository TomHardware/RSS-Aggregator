/* 认证：口令校验（PBKDF2）+ 内存会话 + 登录页。
 *
 * 支持两种口令来源：
 *   1. auth.password_hash：推荐，格式
 *        pbkdf2:sha256:<iterations>$<salt_hex>$<hash_hex>
 *        或 pbkdf2_sha256$<iterations>$<salt_hex>$<hash_hex>
 *   2. auth.password：明文，仅用于试用，启动时会给警告。
 *
 * 会话只存在内存里：重启后需要重新登录，这对单实例自托管是合理取舍，
 * 也避免了把令牌写入磁盘。
 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#define MAX_SESSIONS 256
#define TOKEN_HEX_LEN 32

typedef struct {
    char token[64];
    long expires;
} session_t;

struct auth {
    int enabled;
    char username[64];
    char password_hash[256];
    char plain_password[128];
    int session_days;
    session_t sessions[MAX_SESSIONS];
    size_t session_count;
    rss_mutex_t lock;
};

/* 生成口令哈希，供 --hash-password 使用 */
int auth_make_hash(const char *password, int iterations, char *out, size_t out_size)
{
    uint8_t salt[16];
    random_bytes(salt, sizeof(salt));
    uint8_t digest[32];
    pbkdf2_sha256((const uint8_t *)password, strlen(password), salt, sizeof(salt),
                  iterations > 0 ? iterations : 200000, digest, sizeof(digest));
    char salt_hex[33];
    char hash_hex[65];
    hex_encode(salt, sizeof(salt), salt_hex, sizeof(salt_hex));
    hex_encode(digest, sizeof(digest), hash_hex, sizeof(hash_hex));
    snprintf(out, out_size, "pbkdf2:sha256:%d$%s$%s",
             iterations > 0 ? iterations : 200000, salt_hex, hash_hex);
    return 1;
}

/* 解析 pbkdf2 哈希串，取出迭代次数、盐与摘要 */
static int parse_hash(const char *stored, int *iterations, uint8_t *salt, size_t *salt_len,
                      uint8_t *digest, size_t *digest_len)
{
    if (stored == NULL || *stored == '\0') {
        return 0;
    }
    const char *first = strchr(stored, '$');
    if (first == NULL) {
        return 0;
    }
    const char *second = strchr(first + 1, '$');
    if (second == NULL) {
        return 0;
    }
    /* iterations 是第一个 $ 之前、最后一个 ':' 之后的部分 */
    const char *iter_start = stored;
    const char *iter_sep = NULL;
    for (const char *p = stored; p < first; p++) {
        if (*p == ':') {
            iter_sep = p;
        }
    }
    if (iter_sep != NULL) {
        iter_start = iter_sep + 1;
    }
    *iterations = atoi(iter_start);
    if (*iterations < 1) {
        *iterations = 1;
    }

    size_t salt_hex_len = (size_t)(second - first - 1);
    char salt_hex[128];
    if (salt_hex_len >= sizeof(salt_hex)) {
        return 0;
    }
    memcpy(salt_hex, first + 1, salt_hex_len);
    salt_hex[salt_hex_len] = '\0';

    if (!hex_decode(salt_hex, salt, 64, salt_len)) {
        return 0;
    }
    if (!hex_decode(second + 1, digest, 64, digest_len)) {
        return 0;
    }
    return 1;
}

int auth_verify_password(const char *stored_hash, const char *plain_password,
                         const char *candidate)
{
    if (candidate == NULL) {
        return 0;
    }
    int iterations = 0;
    uint8_t salt[64];
    uint8_t expected[64];
    size_t salt_len = 0, expected_len = 0;
    if (parse_hash(stored_hash, &iterations, salt, &salt_len, expected, &expected_len)) {
        uint8_t actual[64];
        pbkdf2_sha256((const uint8_t *)candidate, strlen(candidate), salt, salt_len,
                      iterations, actual, expected_len);
        return constant_time_equal(actual, expected, expected_len);
    }
    if (plain_password != NULL && *plain_password) {
        size_t expected_len_plain = strlen(plain_password);
        size_t actual_len = strlen(candidate);
        if (expected_len_plain != actual_len) {
            return 0;
        }
        return constant_time_equal((const uint8_t *)candidate,
                                   (const uint8_t *)plain_password, actual_len);
    }
    return 0;
}

auth_t *auth_create(const cfg_t *cfg)
{
    auth_t *auth = (auth_t *)xcalloc(1, sizeof(auth_t));
    rss_mutex_init(&auth->lock);
    snprintf(auth->username, sizeof(auth->username), "%s",
             config_get(cfg, "auth.username", "admin"));
    snprintf(auth->password_hash, sizeof(auth->password_hash), "%s",
             config_get(cfg, "auth.password_hash", ""));
    snprintf(auth->plain_password, sizeof(auth->plain_password), "%s",
             config_get(cfg, "auth.password", ""));
    auth->session_days = (int)config_get_long(cfg, "auth.session_days", 14);
    if (auth->session_days < 1) {
        auth->session_days = 1;
    }

    int wanted = config_get_bool(cfg, "auth.enabled", 1);
    int has_secret = auth->password_hash[0] != '\0' || auth->plain_password[0] != '\0';
    auth->enabled = wanted && has_secret;

    if (!has_secret) {
        LOGW("鉴权未启用：未配置 auth.password_hash 或 auth.password，任何人都能访问。");
    } else if (auth->plain_password[0] != '\0' && auth->password_hash[0] == '\0') {
        LOGW("正在使用明文口令，建议改用哈希：rssagg --hash-password <口令>");
    }
    return auth;
}

void auth_destroy(auth_t *auth)
{
    if (auth == NULL) {
        return;
    }
    rss_mutex_destroy(&auth->lock);
    free(auth);
}

int auth_is_enabled(const auth_t *auth)
{
    return auth->enabled;
}

const char *auth_username(const auth_t *auth)
{
    return auth->username;
}

/* 创建会话，返回令牌（写入调用方缓冲） */
int auth_create_session(auth_t *auth, char *token, size_t token_size)
{
    char fresh[64];
    random_token(fresh, sizeof(fresh));
    snprintf(token, token_size, "%s", fresh);

    rss_mutex_lock(&auth->lock);
    if (auth->session_count >= MAX_SESSIONS) {
        /* 简单淘汰最旧的一批 */
        memmove(&auth->sessions[0], &auth->sessions[1],
                (MAX_SESSIONS - 1) * sizeof(session_t));
        auth->session_count = MAX_SESSIONS - 1;
    }
    session_t *slot = &auth->sessions[auth->session_count++];
    snprintf(slot->token, sizeof(slot->token), "%s", fresh);
    slot->expires = now_epoch() + (long)auth->session_days * 86400;
    rss_mutex_unlock(&auth->lock);
    return 1;
}

/* 从 Cookie 头里取出 rss_session */
static int extract_session_token(const char *cookie, char *out, size_t out_size)
{
    if (cookie == NULL) {
        return 0;
    }
    const char *cursor = cookie;
    while (cursor && *cursor) {
        while (*cursor == ' ' || *cursor == ';') {
            cursor++;
        }
        if (str_starts(cursor, "rss_session=")) {
            const char *value = cursor + strlen("rss_session=");
            size_t len = strcspn(value, ";");
            if (len >= out_size) {
                len = out_size - 1;
            }
            memcpy(out, value, len);
            out[len] = '\0';
            return 1;
        }
        const char *semi = strchr(cursor, ';');
        cursor = semi ? semi + 1 : NULL;
    }
    return 0;
}

int auth_validate(const auth_t *auth, const char *cookie_header)
{
    if (!auth->enabled) {
        return 1;
    }
    if (cookie_header == NULL || *cookie_header == '\0') {
        return 0;
    }
    char token[64];
    if (!extract_session_token(cookie_header, token, sizeof(token))) {
        return 0;
    }
    long now = now_epoch();
    int valid = 0;
    rss_mutex_lock((rss_mutex_t *)&auth->lock);
    for (size_t i = 0; i < auth->session_count; i++) {
        if (auth->sessions[i].expires > now &&
            strcmp(auth->sessions[i].token, token) == 0) {
            valid = 1;
            break;
        }
    }
    rss_mutex_unlock((rss_mutex_t *)&auth->lock);
    return valid;
}

void auth_destroy_session(auth_t *auth, const char *cookie_header)
{
    char token[64];
    if (!extract_session_token(cookie_header, token, sizeof(token))) {
        return;
    }
    rss_mutex_lock(&auth->lock);
    for (size_t i = 0; i < auth->session_count; i++) {
        if (strcmp(auth->sessions[i].token, token) == 0) {
            memmove(&auth->sessions[i], &auth->sessions[i + 1],
                    (auth->session_count - i - 1) * sizeof(session_t));
            auth->session_count--;
            break;
        }
    }
    rss_mutex_unlock(&auth->lock);
}

/* 登录页（GET /login） */
void view_login(sb_t *out, const view_ctx_t *ctx, const char *message)
{
    sb_append(out, "<!DOCTYPE html>\n<html lang=\"");
    sb_append(out, ctx->lang ? ctx->lang : "zh");
    sb_append(out, "\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
                   "content=\"width=device-width, initial-scale=1\"><title>");
    sb_append_escaped(out, ctx->lang && strcmp(ctx->lang, "en") == 0 ? "Sign in" : "登录");
    sb_append(out, " · ");
    sb_append_escaped(out, ctx->app_name);
    sb_append(out, "</title><link rel=\"stylesheet\" href=\"/static/app.css\"></head>"
                   "<body data-view=\"all\"><main id=\"main\" class=\"auth-page\">"
                   "<section class=\"card auth-card\">\n<h1>");
    sb_append_escaped(out, ctx->lang && strcmp(ctx->lang, "en") == 0 ? "Sign in" : "登录");
    sb_append(out, "</h1>\n");
    if (message && *message) {
        sb_append(out, "<p class=\"auth-error\">");
        sb_append_escaped(out, message);
        sb_append(out, "</p>\n");
    }
    sb_append(out, "<form method=\"post\" action=\"/login\" class=\"stack\">\n"
                   "<label>");
    sb_append_escaped(out, ctx->lang && strcmp(ctx->lang, "en") == 0 ? "Username" : "用户名");
    sb_append(out, "<input name=\"username\" autocomplete=\"username\" required></label>\n"
                   "<label>");
    sb_append_escaped(out, ctx->lang && strcmp(ctx->lang, "en") == 0 ? "Password" : "口令");
    sb_append(out, "<input name=\"password\" type=\"password\" autocomplete=\"current-password\" required></label>\n"
                   "<button class=\"btn btn-primary\" type=\"submit\">");
    sb_append_escaped(out, ctx->lang && strcmp(ctx->lang, "en") == 0 ? "Continue" : "继续");
    sb_append(out, "</button>\n</form>\n</section>\n</main>\n</body>\n</html>\n");
}
