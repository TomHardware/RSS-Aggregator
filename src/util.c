/* 基础工具：字符串缓冲、转义、UTF-8、文件读写、日志。 */
#include "rssagg.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#define mkdir_one(path) _mkdir(path)
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define mkdir_one(path) mkdir((path), 0775)
#endif

/* -------------------------------------------------------------------------- */
/* 内存                                                                       */
/* -------------------------------------------------------------------------- */
void *xcalloc(size_t count, size_t size)
{
    void *ptr = calloc(count ? count : 1, size ? size : 1);
    if (ptr == NULL) {
        fputs("fatal: out of memory\n", stderr);
        abort();
    }
    return ptr;
}

void *xrealloc(void *ptr, size_t size)
{
    void *next = realloc(ptr, size ? size : 1);
    if (next == NULL) {
        fputs("fatal: out of memory\n", stderr);
        abort();
    }
    return next;
}

char *xstrdup(const char *text)
{
    if (text == NULL) {
        text = "";
    }
    size_t len = strlen(text);
    char *copy = (char *)xcalloc(len + 1, 1);
    memcpy(copy, text, len);
    return copy;
}

/* -------------------------------------------------------------------------- */
/* 字符串缓冲                                                                 */
/* -------------------------------------------------------------------------- */
void sb_init(sb_t *sb)
{
    sb->cap = 256;
    sb->len = 0;
    sb->data = (char *)xcalloc(sb->cap, 1);
}

void sb_free(sb_t *sb)
{
    free(sb->data);
    sb->data = NULL;
    sb->len = sb->cap = 0;
}

void sb_reserve(sb_t *sb, size_t extra)
{
    if (sb->len + extra + 1 <= sb->cap) {
        return;
    }
    size_t want = sb->cap;
    while (want < sb->len + extra + 1) {
        want *= 2;
    }
    sb->data = (char *)xrealloc(sb->data, want);
    sb->cap = want;
}

void sb_append_n(sb_t *sb, const char *text, size_t len)
{
    if (text == NULL || len == 0) {
        return;
    }
    sb_reserve(sb, len);
    memcpy(sb->data + sb->len, text, len);
    sb->len += len;
    sb->data[sb->len] = '\0';
}

void sb_append(sb_t *sb, const char *text)
{
    if (text != NULL) {
        sb_append_n(sb, text, strlen(text));
    }
}

void sb_appendf(sb_t *sb, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char stack_buf[1024];
    int written = vsnprintf(stack_buf, sizeof(stack_buf), fmt, args);
    va_end(args);

    if (written < 0) {
        return;
    }
    if ((size_t)written < sizeof(stack_buf)) {
        sb_append_n(sb, stack_buf, (size_t)written);
        return;
    }

    char *heap = (char *)xcalloc((size_t)written + 1, 1);
    va_start(args, fmt);
    vsnprintf(heap, (size_t)written + 1, fmt, args);
    va_end(args);
    sb_append_n(sb, heap, (size_t)written);
    free(heap);
}

void sb_append_long(sb_t *sb, long value)
{
    sb_appendf(sb, "%ld", value);
}

/* HTML 转义：& < > " ' */
void sb_append_escaped(sb_t *sb, const char *text)
{
    if (text == NULL) {
        return;
    }
    for (const char *p = text; *p; p++) {
        switch (*p) {
        case '&': sb_append(sb, "&amp;"); break;
        case '<': sb_append(sb, "&lt;"); break;
        case '>': sb_append(sb, "&gt;"); break;
        case '"': sb_append(sb, "&quot;"); break;
        case '\'': sb_append(sb, "&#39;"); break;
        default: sb_append_n(sb, p, 1); break;
        }
    }
}

/* JSON 字符串内容转义（不含两侧引号） */
void sb_append_json(sb_t *sb, const char *text)
{
    if (text == NULL) {
        return;
    }
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        switch (*p) {
        case '"': sb_append(sb, "\\\""); break;
        case '\\': sb_append(sb, "\\\\"); break;
        case '\n': sb_append(sb, "\\n"); break;
        case '\r': sb_append(sb, "\\r"); break;
        case '\t': sb_append(sb, "\\t"); break;
        default:
            if (*p < 0x20) {
                sb_appendf(sb, "\\u%04x", *p);
            } else {
                sb_append_n(sb, (const char *)p, 1);
            }
        }
    }
}

/* -------------------------------------------------------------------------- */
/* 字符串                                                                     */
/* -------------------------------------------------------------------------- */
char *trim_inplace(char *text)
{
    if (text == NULL) {
        return NULL;
    }
    char *start = text;
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }
    char *end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    if (start != text) {
        memmove(text, start, (size_t)(end - start) + 1);
    }
    return text;
}

int str_ieq(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

int str_starts(const char *text, const char *prefix)
{
    if (text == NULL || prefix == NULL) {
        return 0;
    }
    size_t len = strlen(prefix);
    return strncmp(text, prefix, len) == 0;
}

int str_contains(const char *haystack, const char *needle)
{
    if (haystack == NULL || needle == NULL || *needle == '\0') {
        return 0;
    }
    return strstr(haystack, needle) != NULL;
}

int str_ends_with(const char *text, const char *suffix)
{
    if (text == NULL || suffix == NULL) {
        return 0;
    }
    size_t text_len = strlen(text);
    size_t suffix_len = strlen(suffix);
    if (suffix_len > text_len) {
        return 0;
    }
    return strcmp(text + text_len - suffix_len, suffix) == 0;
}

long now_epoch(void)
{
    return (long)time(NULL);
}

void format_time(long epoch, char *out, size_t out_size)
{
    if (epoch <= 0) {
        out[0] = '\0';
        return;
    }
    time_t value = (time_t)epoch;
    struct tm tm_value;
#ifdef _WIN32
    localtime_s(&tm_value, &value);
#else
    localtime_r(&value, &tm_value);
#endif
    strftime(out, out_size, "%Y-%m-%d %H:%M", &tm_value);
}

/* 返回下一个 UTF-8 码点的起点 */
const char *utf8_next(const char *text)
{
    if (text == NULL || *text == '\0') {
        return text;
    }
    unsigned char lead = (unsigned char)*text;
    int step = 1;
    if ((lead & 0xE0) == 0xC0) {
        step = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        step = 3;
    } else if ((lead & 0xF8) == 0xF0) {
        step = 4;
    }
    const char *next = text + step;
    /* 不允许越过字符串结尾 */
    for (int i = 0; i < step; i++) {
        if (text[i] == '\0') {
            return text + 1;
        }
    }
    return next;
}

size_t utf8_length(const char *text)
{
    size_t count = 0;
    for (const char *p = text; p && *p;) {
        p = utf8_next(p);
        count++;
    }
    return count;
}

void utf8_truncate(char *text, size_t max_chars)
{
    if (text == NULL) {
        return;
    }
    size_t count = 0;
    for (char *p = text; *p;) {
        const char *next = utf8_next(p);
        if (count == max_chars) {
            *p = '\0';
            return;
        }
        count++;
        p = (char *)next;
    }
}

/* 常见 HTML 实体反转义 */
int html_unescape_inplace(char *text)
{
    if (text == NULL) {
        return 0;
    }
    sb_t out;
    sb_init(&out);
    for (char *p = text; *p;) {
        if (*p == '&') {
            if (str_starts(p, "&amp;")) { sb_append(&out, "&"); p += 5; continue; }
            if (str_starts(p, "&lt;")) { sb_append(&out, "<"); p += 4; continue; }
            if (str_starts(p, "&gt;")) { sb_append(&out, ">"); p += 4; continue; }
            if (str_starts(p, "&quot;")) { sb_append(&out, "\""); p += 6; continue; }
            if (str_starts(p, "&#39;")) { sb_append(&out, "'"); p += 5; continue; }
            if (str_starts(p, "&apos;")) { sb_append(&out, "'"); p += 6; continue; }
            if (str_starts(p, "&nbsp;")) { sb_append(&out, " "); p += 6; continue; }
        }
        sb_append_n(&out, p, 1);
        p++;
    }
    strncpy(text, out.data, out.len);
    text[out.len] = '\0';
    sb_free(&out);
    return 1;
}

/* %XX 解码，并把 '+' 转为空格 */
int url_decode_inplace(char *text)
{
    if (text == NULL) {
        return 0;
    }
    char *write = text;
    for (char *read = text; *read; read++) {
        if (*read == '%' && isxdigit((unsigned char)read[1]) && isxdigit((unsigned char)read[2])) {
            char hex[3] = {read[1], read[2], '\0'};
            *write++ = (char)strtol(hex, NULL, 16);
            read += 2;
        } else if (*read == '+') {
            *write++ = ' ';
        } else {
            *write++ = *read;
        }
    }
    *write = '\0';
    return 1;
}

void url_encode_append(sb_t *sb, const char *text)
{
    static const char *hex = "0123456789ABCDEF";
    for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            sb_append_n(sb, (const char *)p, 1);
        } else {
            char encoded[4] = {'%', hex[*p >> 4], hex[*p & 0x0F], '\0'};
            sb_append(sb, encoded);
        }
    }
}

/* TSV 字段：转义 \\ \t \n \r */
void tsv_escape_append(sb_t *sb, const char *text)
{
    for (const char *p = text ? text : ""; *p; p++) {
        switch (*p) {
        case '\\': sb_append(sb, "\\\\"); break;
        case '\t': sb_append(sb, "\\t"); break;
        case '\n': sb_append(sb, "\\n"); break;
        case '\r': sb_append(sb, "\\r"); break;
        default: sb_append_n(sb, p, 1); break;
        }
    }
}

int tsv_unescape_inplace(char *text)
{
    if (text == NULL) {
        return 0;
    }
    char *write = text;
    for (char *read = text; *read; read++) {
        if (*read == '\\' && read[1]) {
            read++;
            switch (*read) {
            case 't': *write++ = '\t'; break;
            case 'n': *write++ = '\n'; break;
            case 'r': *write++ = '\r'; break;
            case '\\': *write++ = '\\'; break;
            default: *write++ = *read; break;
            }
        } else {
            *write++ = *read;
        }
    }
    *write = '\0';
    return 1;
}

/* 从 JSON 里取 "key":"value"，支持常见转义 */
int json_extract_string(const char *json, const char *key, char *out, size_t out_size)
{
    if (json == NULL || key == NULL || out_size == 0) {
        return 0;
    }
    out[0] = '\0';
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
    while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n') {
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
            default: out[written++] = *cursor; break;
            }
            cursor++;
        } else {
            out[written++] = *cursor++;
        }
    }
    out[written] = '\0';
    return written > 0;
}

/* -------------------------------------------------------------------------- */
/* 文件                                                                       */
/* -------------------------------------------------------------------------- */
char *read_file(const char *path, size_t *out_size)
{
    FILE *fh = fopen(path, "rb");
    if (fh == NULL) {
        if (out_size) {
            *out_size = 0;
        }
        return NULL;
    }
    if (fseek(fh, 0, SEEK_END) != 0) {
        fclose(fh);
        return NULL;
    }
    long size = ftell(fh);
    if (size < 0) {
        fclose(fh);
        return NULL;
    }
    rewind(fh);
    char *data = (char *)xcalloc((size_t)size + 1, 1);
    size_t read_size = fread(data, 1, (size_t)size, fh);
    fclose(fh);
    data[read_size] = '\0';
    if (out_size) {
        *out_size = read_size;
    }
    return data;
}

int write_file_atomic(const char *path, const char *data, size_t size)
{
    char temp[600];
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    FILE *fh = fopen(temp, "wb");
    if (fh == NULL) {
        return 0;
    }
    size_t written = fwrite(data, 1, size, fh);
    fflush(fh);
    fclose(fh);
    if (written != size) {
        remove(temp);
        return 0;
    }
#ifdef _WIN32
    remove(path);
#endif
    if (rename(temp, path) != 0) {
        remove(temp);
        return 0;
    }
    return 1;
}

int mkdir_p(const char *path)
{
    if (path == NULL || *path == '\0') {
        return 0;
    }
    char buffer[600];
    snprintf(buffer, sizeof(buffer), "%s", path);
    for (char *p = buffer + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            mkdir_one(buffer);
            *p = saved;
        }
    }
    mkdir_one(buffer);
    return 1;
}

int ensure_dir(const char *path)
{
    return mkdir_p(path);
}

/* -------------------------------------------------------------------------- */
/* 日志                                                                       */
/* -------------------------------------------------------------------------- */
static FILE *g_log_file = NULL;
static log_level_t g_log_level = LOG_INFO;

static const char *level_name(log_level_t level)
{
    switch (level) {
    case LOG_DEBUG: return "DEBUG";
    case LOG_INFO: return "INFO";
    case LOG_WARN: return "WARN";
    case LOG_ERROR: return "ERROR";
    default: return "INFO";
    }
}

void log_init(const char *file_path, log_level_t level)
{
    g_log_level = level;
    if (file_path != NULL && *file_path) {
        g_log_file = fopen(file_path, "ab");
    }
}

void log_close(void)
{
    if (g_log_file) {
        fclose(g_log_file);
        g_log_file = NULL;
    }
}

void log_msg(log_level_t level, const char *fmt, ...)
{
    if (level < g_log_level) {
        return;
    }
    char message[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    char stamp[32];
    time_t now = time(NULL);
    struct tm tm_value;
#ifdef _WIN32
    localtime_s(&tm_value, &now);
#else
    localtime_r(&now, &tm_value);
#endif
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm_value);

    fprintf(stderr, "%s - %-5s - %s\n", stamp, level_name(level), message);
    if (g_log_file) {
        fprintf(g_log_file, "%s - %-5s - %s\n", stamp, level_name(level), message);
        fflush(g_log_file);
    }
}
