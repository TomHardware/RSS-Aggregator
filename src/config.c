/* 配置解析：只支持 config.yaml 用到的子集（两级缩进的 key: value）。 */
#include "rssagg.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void cfg_add(cfg_t *cfg, const char *key, const char *value)
{
    if (cfg->count == cfg->cap) {
        cfg->cap = cfg->cap ? cfg->cap * 2 : 32;
        cfg->entries = (cfg_entry_t *)xrealloc(cfg->entries, cfg->cap * sizeof(cfg_entry_t));
    }
    cfg->entries[cfg->count].key = xstrdup(key);
    cfg->entries[cfg->count].value = xstrdup(value);
    cfg->count++;
}

static void strip_quotes(char *text)
{
    size_t len = strlen(text);
    if (len >= 2 && ((text[0] == '"' && text[len - 1] == '"') ||
                     (text[0] == '\'' && text[len - 1] == '\''))) {
        memmove(text, text + 1, len - 2);
        text[len - 2] = '\0';
    }
}

/* 去掉行尾注释：只在引号外且 '#' 前有空白时截断 */
static void strip_comment(char *text)
{
    int in_single = 0;
    int in_double = 0;
    for (char *p = text; *p; p++) {
        if (*p == '\'' && !in_double) {
            in_single = !in_single;
        } else if (*p == '"' && !in_single) {
            in_double = !in_double;
        } else if (*p == '#' && !in_single && !in_double) {
            if (p == text || isspace((unsigned char)p[-1])) {
                *p = '\0';
                return;
            }
        }
    }
}

int config_load(cfg_t *cfg, const char *path)
{
    memset(cfg, 0, sizeof(*cfg));
    size_t size = 0;
    char *content = read_file(path, &size);
    if (content == NULL) {
        return 0;
    }

    char section[128] = "";
    char *line = content;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next = '\0';
        }

        char raw[1024];
        snprintf(raw, sizeof(raw), "%s", line);
        /* 去掉行尾 \r */
        size_t raw_len = strlen(raw);
        if (raw_len && raw[raw_len - 1] == '\r') {
            raw[raw_len - 1] = '\0';
        }
        strip_comment(raw);

        char *text = trim_inplace(raw);
        if (*text == '\0') {
            line = next ? next + 1 : NULL;
            continue;
        }

        /* 计算缩进（2 空格一级） */
        int indent = 0;
        for (char *p = line; *p == ' '; p++) {
            indent++;
        }

        char *colon = strchr(text, ':');
        if (colon == NULL) {
            line = next ? next + 1 : NULL;
            continue;
        }
        *colon = '\0';
        char *key = trim_inplace(text);
        char *value = trim_inplace(colon + 1);
        strip_quotes(value);

        if (*value == '\0') {
            /* 这是一个 section 头 */
            if (indent == 0) {
                snprintf(section, sizeof(section), "%s", key);
            }
            line = next ? next + 1 : NULL;
            continue;
        }

        char full_key[256];
        if (indent == 0) {
            snprintf(full_key, sizeof(full_key), "%s", key);
        } else if (section[0]) {
            snprintf(full_key, sizeof(full_key), "%s.%s", section, key);
        } else {
            snprintf(full_key, sizeof(full_key), "%s", key);
        }
        cfg_add(cfg, full_key, value);

        line = next ? next + 1 : NULL;
    }
    free(content);
    return cfg->count > 0;
}

void config_free(cfg_t *cfg)
{
    for (size_t i = 0; i < cfg->count; i++) {
        free(cfg->entries[i].key);
        free(cfg->entries[i].value);
    }
    free(cfg->entries);
    memset(cfg, 0, sizeof(*cfg));
}

const char *config_get(const cfg_t *cfg, const char *key, const char *fallback)
{
    for (size_t i = 0; i < cfg->count; i++) {
        if (strcmp(cfg->entries[i].key, key) == 0) {
            return cfg->entries[i].value;
        }
    }
    return fallback;
}

long config_get_long(const cfg_t *cfg, const char *key, long fallback)
{
    const char *value = config_get(cfg, key, NULL);
    if (value == NULL) {
        return fallback;
    }
    char *end = NULL;
    long parsed = strtol(value, &end, 10);
    if (end == value) {
        return fallback;
    }
    return parsed;
}

int config_get_bool(const cfg_t *cfg, const char *key, int fallback)
{
    const char *value = config_get(cfg, key, NULL);
    if (value == NULL) {
        return fallback;
    }
    if (str_ieq(value, "true") || str_ieq(value, "yes") || strcmp(value, "1") == 0) {
        return 1;
    }
    if (str_ieq(value, "false") || str_ieq(value, "no") || strcmp(value, "0") == 0) {
        return 0;
    }
    return fallback;
}
