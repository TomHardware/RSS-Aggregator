/* 存储：TSV 落盘 + 内存数组。个人规模下整表重写足够快，也便于备份。 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

static void store_path(store_t *store, const char *name, char *out, size_t out_size)
{
    snprintf(out, out_size, "%s%c%s", store->data_dir, PATH_SEP == '\\' ? '\\' : '/', name);
}

static void ensure_capacity_sources(store_t *store, size_t extra)
{
    if (store->source_count + extra <= store->source_cap) {
        return;
    }
    size_t want = store->source_cap ? store->source_cap : 16;
    while (want < store->source_count + extra) {
        want *= 2;
    }
    store->sources = (source_t *)xrealloc(store->sources, want * sizeof(source_t));
    store->source_cap = want;
}

static void ensure_capacity_articles(store_t *store, size_t extra)
{
    if (store->article_count + extra <= store->article_cap) {
        return;
    }
    size_t want = store->article_cap ? store->article_cap : 128;
    while (want < store->article_count + extra) {
        want *= 2;
    }
    store->articles = (article_t *)xrealloc(store->articles, want * sizeof(article_t));
    store->article_cap = want;
}

int store_init(store_t *store, const char *data_dir)
{
    memset(store, 0, sizeof(*store));
    snprintf(store->data_dir, sizeof(store->data_dir), "%s", data_dir ? data_dir : "data");
    rss_mutex_init(&store->lock);
    store->next_source_id = 1;
    store->next_article_id = 1;
    return 1;
}

void store_free(store_t *store)
{
    free(store->sources);
    free(store->articles);
    rss_mutex_destroy(&store->lock);
    memset(store, 0, sizeof(*store));
}

/* 按 TAB 切分（字段已在写盘时转义，不含裸 TAB） */
static int split_tabs(char *line, char **fields, int max_fields)
{
    int count = 0;
    char *start = line;
    for (char *p = line;; p++) {
        if (*p == '\t' || *p == '\0') {
            if (count >= max_fields) {
                return count;
            }
            fields[count++] = start;
            if (*p == '\0') {
                break;
            }
            *p = '\0';
            start = p + 1;
        }
    }
    return count;
}

int store_load(store_t *store)
{
    char path[600];
    long max_source_id = 0;
    long max_article_id = 0;

    store_path(store, "sources.tsv", path, sizeof(path));
    size_t size = 0;
    char *content = read_file(path, &size);
    if (content) {
        /* 跳过 UTF-8 BOM：外部工具写出的文件常带 BOM，会让第一个字段解析失败 */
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
            if (*line) {
                char *fields[7] = {0};
                int count = split_tabs(line, fields, 7);
                if (count >= 6) {
                    source_t src;
                    memset(&src, 0, sizeof(src));
                    src.id = atol(fields[0]);
                    snprintf(src.name, sizeof(src.name), "%s", fields[1]);
                    snprintf(src.url, sizeof(src.url), "%s", fields[2]);
                    snprintf(src.category, sizeof(src.category), "%s", fields[3]);
                    src.interval = (int)atol(fields[4]);
                    src.enabled = atoi(fields[5]) ? 1 : 0;
                    src.last_fetched = count >= 7 ? atol(fields[6]) : 0;
                    tsv_unescape_inplace(src.name);
                    tsv_unescape_inplace(src.url);
                    tsv_unescape_inplace(src.category);
                    ensure_capacity_sources(store, 1);
                    store->sources[store->source_count++] = src;
                    if (src.id > max_source_id) {
                        max_source_id = src.id;
                    }
                }
            }
            line = next ? next + 1 : NULL;
        }
        free(content);
    }

    store_path(store, "articles.tsv", path, sizeof(path));
    content = read_file(path, &size);
    if (content) {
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
            if (*line) {
                char *fields[9] = {0};
                int count = split_tabs(line, fields, 9);
                if (count >= 8) {
                    article_t art;
                    memset(&art, 0, sizeof(art));
                    art.id = atol(fields[0]);
                    art.source_id = atol(fields[1]);
                    if (art.id <= 0) {
                        /* 早期版本写坏的 id（例如 BOM 导致解析成 0）：补一个合法编号，
                           不要丢数据 */
                        art.id = max_article_id + 1;
                    }
                    snprintf(art.title, sizeof(art.title), "%s", fields[2]);
                    snprintf(art.link, sizeof(art.link), "%s", fields[3]);
                    snprintf(art.summary, sizeof(art.summary), "%s", fields[4]);
                    art.published = atol(fields[5]);
                    art.read = atoi(fields[6]) ? 1 : 0;
                    art.bookmarked = count >= 9 ? (atoi(fields[8]) ? 1 : 0) : (atoi(fields[7]) ? 1 : 0);
                    /* 第 8 列保留给扩展字段；旧文件里 bookmarked 在第 8 列 */
                    if (count == 8) {
                        art.bookmarked = atoi(fields[7]) ? 1 : 0;
                    }
                    tsv_unescape_inplace(art.title);
                    tsv_unescape_inplace(art.link);
                    tsv_unescape_inplace(art.summary);
                    ensure_capacity_articles(store, 1);
                    store->articles[store->article_count++] = art;
                    if (art.id > max_article_id) {
                        max_article_id = art.id;
                    }
                }
            }
            line = next ? next + 1 : NULL;
        }
        free(content);
    }

    store->next_source_id = max_source_id + 1;
    store->next_article_id = max_article_id + 1;
    return 1;
}

int store_save_sources(store_t *store)
{
    sb_t out;
    sb_init(&out);
    for (size_t i = 0; i < store->source_count; i++) {
        const source_t *src = &store->sources[i];
        sb_appendf(&out, "%ld\t", src->id);
        tsv_escape_append(&out, src->name);
        sb_append(&out, "\t");
        tsv_escape_append(&out, src->url);
        sb_append(&out, "\t");
        tsv_escape_append(&out, src->category);
        sb_appendf(&out, "\t%d\t%d\t%ld\n", src->interval, src->enabled, src->last_fetched);
    }
    char path[600];
    store_path(store, "sources.tsv", path, sizeof(path));
    int ok = write_file_atomic(path, out.data, out.len);
    sb_free(&out);
    return ok;
}

int store_save_articles(store_t *store)
{
    sb_t out;
    sb_init(&out);
    for (size_t i = 0; i < store->article_count; i++) {
        const article_t *art = &store->articles[i];
        sb_appendf(&out, "%ld\t%ld\t", art->id, art->source_id);
        tsv_escape_append(&out, art->title);
        sb_append(&out, "\t");
        tsv_escape_append(&out, art->link);
        sb_append(&out, "\t");
        tsv_escape_append(&out, art->summary);
        sb_appendf(&out, "\t%ld\t%d\t%d\n", art->published, art->read, art->bookmarked);
    }
    char path[600];
    store_path(store, "articles.tsv", path, sizeof(path));
    int ok = write_file_atomic(path, out.data, out.len);
    sb_free(&out);
    return ok;
}

source_t *store_find_source(store_t *store, long id)
{
    for (size_t i = 0; i < store->source_count; i++) {
        if (store->sources[i].id == id) {
            return &store->sources[i];
        }
    }
    return NULL;
}

article_t *store_find_article(store_t *store, long id)
{
    for (size_t i = 0; i < store->article_count; i++) {
        if (store->articles[i].id == id) {
            return &store->articles[i];
        }
    }
    return NULL;
}

long store_add_source(store_t *store, const char *name, const char *url,
                      const char *category, int interval)
{
    rss_mutex_lock(&store->lock);
    ensure_capacity_sources(store, 1);
    source_t *src = &store->sources[store->source_count++];
    memset(src, 0, sizeof(*src));
    src->id = store->next_source_id++;
    snprintf(src->name, sizeof(src->name), "%s", name ? name : "");
    snprintf(src->url, sizeof(src->url), "%s", url ? url : "");
    snprintf(src->category, sizeof(src->category), "%s", category && *category ? category : "General");
    src->interval = interval > 0 ? interval : 30;
    src->enabled = 1;
    long id = src->id;
    rss_mutex_unlock(&store->lock);
    store_save_sources(store);
    return id;
}

int store_add_article(store_t *store, long source_id, const char *title, const char *link,
                      const char *summary, long published)
{
    rss_mutex_lock(&store->lock);
    /* 链接去重 */
    for (size_t i = 0; i < store->article_count; i++) {
        if (strcmp(store->articles[i].link, link ? link : "") == 0) {
            rss_mutex_unlock(&store->lock);
            return 0;
        }
    }
    ensure_capacity_articles(store, 1);
    article_t *art = &store->articles[store->article_count++];
    memset(art, 0, sizeof(*art));
    art->id = store->next_article_id++;
    art->source_id = source_id;
    snprintf(art->title, sizeof(art->title), "%s", title ? title : "");
    snprintf(art->link, sizeof(art->link), "%s", link ? link : "");
    snprintf(art->summary, sizeof(art->summary), "%s", summary ? summary : "");
    art->published = published > 0 ? published : now_epoch();
    rss_mutex_unlock(&store->lock);
    return 1;
}

long store_mark_all_read(store_t *store, int read)
{
    long changed = 0;
    rss_mutex_lock(&store->lock);
    for (size_t i = 0; i < store->article_count; i++) {
        if (store->articles[i].read != read) {
            store->articles[i].read = read;
            changed++;
        }
    }
    rss_mutex_unlock(&store->lock);
    if (changed) {
        store_save_articles(store);
    }
    return changed;
}

long store_count_unread(store_t *store)
{
    long count = 0;
    rss_mutex_lock(&store->lock);
    for (size_t i = 0; i < store->article_count; i++) {
        if (!store->articles[i].read) {
            count++;
        }
    }
    rss_mutex_unlock(&store->lock);
    return count;
}
