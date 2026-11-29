/* 检查更新：查询 GitHub 仓库的最新发布版本。 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#define UPDATE_REPO "TomHardware/RSS-Aggregator"
#define UPDATE_API "https://api.github.com/repos/TomHardware/RSS-Aggregator/releases/latest"
#define UPDATE_TAGS "https://api.github.com/repos/TomHardware/RSS-Aggregator/tags"

/* 从 JSON 里取第一个 "key":"value" 的字符串值 */
static int json_string(const char *json, const char *key, char *out, size_t out_size)
{
    if (json == NULL || key == NULL) {
        return 0;
    }
    char pattern[64];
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
    const char *end = strchr(cursor, '"');
    if (end == NULL) {
        return 0;
    }
    size_t len = (size_t)(end - cursor);
    if (len >= out_size) {
        len = out_size - 1;
    }
    memcpy(out, cursor, len);
    out[len] = '\0';
    return 1;
}

const char *rssagg_version(void)
{
    return "2.2.0";
}

/* 版本号比较：只比较数字段，忽略前缀 v 与非数字后缀 */
int version_compare(const char *left, const char *right)
{
    while (*left && (*left == 'v' || *left == 'V')) {
        left++;
    }
    while (*right && (*right == 'v' || *right == 'V')) {
        right++;
    }
    for (int part = 0; part < 3; part++) {
        int a = atoi(left);
        int b = atoi(right);
        if (a != b) {
            return a > b ? 1 : -1;
        }
        while (*left && *left != '.') {
            left++;
        }
        while (*right && *right != '.') {
            right++;
        }
        if (*left == '.') {
            left++;
        }
        if (*right == '.') {
            right++;
        }
    }
    return 0;
}

int update_check(update_info_t *info)
{
    memset(info, 0, sizeof(*info));
    snprintf(info->current, sizeof(info->current), "%s", rssagg_version());

    sb_t body;
    sb_init(&body);
    int ok = http_get_json(UPDATE_API, &body, 256 * 1024);
    if (!ok || body.len == 0) {
        sb_free(&body);
        sb_init(&body);
        ok = http_get_json(UPDATE_TAGS, &body, 256 * 1024);
    }

    if (!ok || body.len == 0) {
        snprintf(info->message, sizeof(info->message),
                 "无法连接 GitHub，请检查网络后重试。");
        sb_free(&body);
        return 0;
    }

    char tag[64] = "";
    char url[512] = "";
    if (!json_string(body.data, "tag_name", tag, sizeof(tag))) {
        /* tags 接口是数组，取第一个 "name" */
        json_string(body.data, "name", tag, sizeof(tag));
    }
    json_string(body.data, "html_url", url, sizeof(url));
    sb_free(&body);

    if (tag[0] == '\0') {
        snprintf(info->message, sizeof(info->message), "未能解析版本信息。");
        return 0;
    }

    snprintf(info->latest, sizeof(info->latest), "%s", tag);
    if (url[0]) {
        snprintf(info->url, sizeof(info->url), "%s", url);
    } else {
        snprintf(info->url, sizeof(info->url),
                 "https://github.com/" UPDATE_REPO "/releases");
    }

    int cmp = version_compare(tag, rssagg_version());
    if (cmp > 0) {
        snprintf(info->message, sizeof(info->message),
                 "发现新版本 %s（当前 %s）。", tag, rssagg_version());
        info->has_update = 1;
    } else {
        snprintf(info->message, sizeof(info->message),
                 "已是最新版本（%s）。", rssagg_version());
        info->has_update = 0;
    }
    return 1;
}

const char *update_repo_url(void)
{
    return "https://github.com/" UPDATE_REPO;
}
