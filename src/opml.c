/* OPML 导入导出：订阅源的备份与迁移。 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

/* 取属性值：<outline text="..." xmlUrl="..." /> */
static int attribute_value(const char *tag_start, const char *tag_end, const char *name,
                           char *out, size_t out_size)
{
    size_t name_len = strlen(name);
    for (const char *p = tag_start; p + name_len < tag_end; p++) {
        if (strncmp(p, name, name_len) != 0) {
            continue;
        }
        const char *cursor = p + name_len;
        while (cursor < tag_end && (*cursor == ' ' || *cursor == '=')) {
            cursor++;
        }
        if (cursor >= tag_end || (*cursor != '"' && *cursor != '\'')) {
            continue;
        }
        char quote = *cursor++;
        const char *value_end = cursor;
        while (value_end < tag_end && *value_end != quote) {
            value_end++;
        }
        size_t len = (size_t)(value_end - cursor);
        if (len >= out_size) {
            len = out_size - 1;
        }
        memcpy(out, cursor, len);
        out[len] = '\0';
        html_unescape_inplace(out);
        return 1;
    }
    return 0;
}

static const char *find_case_insensitive(const char *haystack, const char *needle)
{
    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    size_t needle_len = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < needle_len && p[i] &&
               (p[i] | 0x20) == (needle[i] | 0x20)) {
            i++;
        }
        if (i == needle_len) {
            return p;
        }
    }
    return NULL;
}

int opml_import_file(store_t *store, const char *path)
{
    size_t size = 0;
    char *content = read_file(path, &size);
    if (content == NULL) {
        LOGW("无法读取 OPML: %s", path);
        return -1;
    }

    int imported = 0;
    int skipped = 0;
    const char *cursor = content;
    while (cursor && *cursor) {
        const char *outline = find_case_insensitive(cursor, "<outline");
        if (outline == NULL) {
            break;
        }
        const char *tag_end = strchr(outline, '>');
        if (tag_end == NULL) {
            break;
        }

        char url[600] = "";
        char text[256] = "";
        if (attribute_value(outline, tag_end, "xmlUrl", url, sizeof(url)) && url[0]) {
            int duplicate = 0;
            for (size_t i = 0; i < store->source_count; i++) {
                if (strcmp(store->sources[i].url, url) == 0) {
                    duplicate = 1;
                    break;
                }
            }
            if (duplicate) {
                skipped++;
            } else {
                if (!attribute_value(outline, tag_end, "text", text, sizeof(text)) ||
                    text[0] == '\0') {
                    if (!attribute_value(outline, tag_end, "title", text, sizeof(text)) ||
                        text[0] == '\0') {
                        snprintf(text, sizeof(text), "%s", url);
                    }
                }
                store_add_source(store, text, url, "General", 30);
                imported++;
            }
        }
        cursor = tag_end + 1;
    }

    free(content);
    LOGI("OPML 导入完成: 新增 %d，跳过重复 %d", imported, skipped);
    return imported;
}

int opml_export_file(store_t *store, const char *path)
{
    sb_t out;
    sb_init(&out);
    sb_append(&out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<opml version=\"2.0\">\n  <head>\n"
                    "    <title>RSS Aggregator subscriptions</title>\n"
                    "  </head>\n  <body>\n");
    for (size_t i = 0; i < store->source_count; i++) {
        const source_t *src = &store->sources[i];
        sb_append(&out, "    <outline type=\"rss\" text=\"");
        sb_append_escaped(&out, src->name);
        sb_append(&out, "\" title=\"");
        sb_append_escaped(&out, src->name);
        sb_append(&out, "\" xmlUrl=\"");
        sb_append_escaped(&out, src->url);
        sb_append(&out, "\" />\n");
    }
    sb_append(&out, "  </body>\n</opml>\n");

    int ok = write_file_atomic(path, out.data, out.len);
    sb_free(&out);
    return ok;
}
