/* 摘要缓存：每篇文章一份，按模型区分，落盘为 TSV。
 *
 * 设计：
 *   * 进程内一张表，启动时从 data/summaries.tsv 载入；
 *   * 每次生成完成后整表重写（个人规模足够快，也便于备份）；
 *   * 缓存键 = article_id + model，换模型不会误用旧结果。
 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#define MAX_ENTRIES 2048
#define MAX_TEXT 8192

typedef struct {
    long article_id;
    char model[64];
    long updated;
    char text[MAX_TEXT];
} summary_entry_t;

static summary_entry_t *g_entries = NULL;
static size_t g_count = 0;
static size_t g_capacity = 0;
static char g_path[600];

void summaries_init(const char *data_dir)
{
    free(g_entries);
    g_entries = NULL;
    g_count = 0;
    g_capacity = 0;
    snprintf(g_path, sizeof(g_path), "%s/%s", data_dir, "summaries.tsv");
    ensure_dir(data_dir);

    size_t size = 0;
    char *content = read_file(g_path, &size);
    if (content == NULL) {
        return;
    }
    char *line = content;
    if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB &&
        (unsigned char)line[2] == 0xBF) {
        line += 3;
    }
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next = '\0';
        }
        if (*line && g_count < MAX_ENTRIES) {
            /* 字段：id \t model \t updated \t text */
            char *tab1 = strchr(line, '\t');
            char *tab2 = tab1 ? strchr(tab1 + 1, '\t') : NULL;
            char *tab3 = tab2 ? strchr(tab2 + 1, '\t') : NULL;
            if (tab1 && tab2 && tab3) {
                *tab1 = *tab2 = *tab3 = '\0';
                if (g_count == g_capacity) {
                    g_capacity = g_capacity ? g_capacity * 2 : 32;
                    g_entries = (summary_entry_t *)xrealloc(g_entries,
                                                            g_capacity * sizeof(summary_entry_t));
                }
                summary_entry_t *entry = &g_entries[g_count];
                memset(entry, 0, sizeof(*entry));
                entry->article_id = atol(line);
                snprintf(entry->model, sizeof(entry->model), "%s", tab1 + 1);
                entry->updated = atol(tab2 + 1);
                snprintf(entry->text, sizeof(entry->text), "%s", tab3 + 1);
                tsv_unescape_inplace(entry->text);
                g_count++;
            }
        }
        line = next ? next + 1 : NULL;
    }
    free(content);
    LOGI("摘要缓存载入 %zu 条", g_count);
}

static void summaries_flush(void)
{
    sb_t out;
    sb_init(&out);
    for (size_t i = 0; i < g_count; i++) {
        sb_appendf(&out, "%ld\t%s\t%ld\t", g_entries[i].article_id, g_entries[i].model,
                   g_entries[i].updated);
        tsv_escape_append(&out, g_entries[i].text);
        sb_append(&out, "\n");
    }
    write_file_atomic(g_path, out.data, out.len);
    sb_free(&out);
}

const char *summaries_get(long article_id, const char *model)
{
    for (size_t i = 0; i < g_count; i++) {
        if (g_entries[i].article_id == article_id &&
            strcmp(g_entries[i].model, model ? model : "") == 0) {
            return g_entries[i].text;
        }
    }
    return NULL;
}

void summaries_put(long article_id, const char *model, const char *text)
{
    for (size_t i = 0; i < g_count; i++) {
        if (g_entries[i].article_id == article_id &&
            strcmp(g_entries[i].model, model ? model : "") == 0) {
            snprintf(g_entries[i].text, sizeof(g_entries[i].text), "%s", text ? text : "");
            g_entries[i].updated = now_epoch();
            summaries_flush();
            return;
        }
    }
    if (g_count >= MAX_ENTRIES) {
        /* 淘汰最旧的一条 */
        size_t oldest = 0;
        for (size_t i = 1; i < g_count; i++) {
            if (g_entries[i].updated < g_entries[oldest].updated) {
                oldest = i;
            }
        }
        memmove(&g_entries[oldest], &g_entries[oldest + 1],
                (g_count - oldest - 1) * sizeof(summary_entry_t));
        g_count--;
    }
    if (g_count == g_capacity) {
        g_capacity = g_capacity ? g_capacity * 2 : 32;
        g_entries = (summary_entry_t *)xrealloc(g_entries, g_capacity * sizeof(summary_entry_t));
    }
    summary_entry_t *entry = &g_entries[g_count++];
    memset(entry, 0, sizeof(*entry));
    entry->article_id = article_id;
    snprintf(entry->model, sizeof(entry->model), "%s", model ? model : "");
    entry->updated = now_epoch();
    snprintf(entry->text, sizeof(entry->text), "%s", text ? text : "");
    summaries_flush();
}

size_t summaries_count(void)
{
    return g_count;
}

void summaries_free(void)
{
    free(g_entries);
    g_entries = NULL;
    g_count = g_capacity = 0;
}
