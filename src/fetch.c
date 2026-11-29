/* 抓取与解析：WinHTTP 取回内容，极简 RSS/Atom 解析，调度器按期刷新。
 *
 * 解析器只处理 feed 里最常见的结构：<item>/<entry> + title/link/description/
 * summary/content/pubDate/updated。它不是通用 XML 解析器，遇到畸形输入时
 * 宁可少解析几条，也不会崩溃。
 */
#include "rssagg.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

/* -------------------------------------------------------------------------- */
/* 时间解析                                                                   */
/* -------------------------------------------------------------------------- */
static int is_leap(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int days_in_month(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 30;
    }
    if (month == 2 && is_leap(year)) {
        return 29;
    }
    return days[month - 1];
}

/* 公历日期 → Unix 纪元秒（不依赖 timegm） */
static long epoch_from_utc(int year, int month, int day, int hour, int minute, int second)
{
    long days = 0;
    for (int y = 1970; y < year; y++) {
        days += is_leap(y) ? 366 : 365;
    }
    for (int m = 1; m < month; m++) {
        days += days_in_month(year, m);
    }
    days += day - 1;
    return days * 86400L + hour * 3600L + minute * 60L + second;
}

static int month_from_name(const char *name)
{
    static const char *names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for (int i = 0; i < 12; i++) {
        if (strncmp(name, names[i], 3) == 0) {
            return i + 1;
        }
    }
    return 0;
}

/* 支持 RFC 822 与 ISO 8601 两种常见写法 */
long parse_date(const char *text)
{
    if (text == NULL || *text == '\0') {
        return 0;
    }
    while (*text && !isalnum((unsigned char)*text)) {
        text++;
    }

    /* ISO 8601: 2025-11-01T10:00:00 */
    if (isdigit((unsigned char)text[0]) && isdigit((unsigned char)text[1]) &&
        isdigit((unsigned char)text[2]) && isdigit((unsigned char)text[3]) && text[4] == '-') {
        int year = atoi(text);
        int month = atoi(text + 5);
        int day = atoi(text + 8);
        int hour = 0, minute = 0, second = 0;
        const char *tpos = strchr(text, 'T');
        if (tpos == NULL) {
            tpos = strchr(text, ' ');
        }
        if (tpos) {
            hour = atoi(tpos + 1);
            minute = atoi(tpos + 4);
            second = atoi(tpos + 7);
        }
        return epoch_from_utc(year, month, day, hour, minute, second);
    }

    /* RFC 822: Sat, 01 Nov 2025 10:00:00 GMT */
    const char *comma = strchr(text, ',');
    if (comma) {
        text = comma + 1;
        while (*text == ' ') {
            text++;
        }
    }
    char day_buf[8] = {0};
    char month_buf[8] = {0};
    char year_buf[8] = {0};
    char time_buf[16] = {0};
    if (sscanf(text, "%7s %7s %7s %15s", day_buf, month_buf, year_buf, time_buf) < 4) {
        return 0;
    }
    int day = atoi(day_buf);
    int month = month_from_name(month_buf);
    int year = atoi(year_buf);
    int hour = 0, minute = 0, second = 0;
    sscanf(time_buf, "%d:%d:%d", &hour, &minute, &second);
    if (year < 1970 || month == 0) {
        return 0;
    }
    return epoch_from_utc(year, month, day, hour, minute, second);
}

/* -------------------------------------------------------------------------- */
/* HTTP 客户端                                                                */
/* -------------------------------------------------------------------------- */
#ifdef _WIN32
static int http_get_windows_ex(const char *url, const char *extra_headers, sb_t *out,
                               int max_bytes)
{
    int secure = str_starts(url, "https://") ? 1 : 0;
    const char *host_start = strstr(url, "://");
    if (host_start == NULL) {
        return 0;
    }
    host_start += 3;
    const char *path_start = strchr(host_start, '/');
    char host[256];
    if (path_start) {
        size_t host_len = (size_t)(path_start - host_start);
        if (host_len >= sizeof(host)) {
            return 0;
        }
        memcpy(host, host_start, host_len);
        host[host_len] = '\0';
    } else {
        snprintf(host, sizeof(host), "%s", host_start);
    }
    const char *path = path_start ? path_start : "/";

    /* host 可能带端口：127.0.0.1:8080；WinHttpConnect 要求分开放 */
    char host_only[256];
    int port = secure ? 443 : 80;
    const char *colon = strrchr(host, ':');
    if (colon != NULL) {
        size_t host_len = (size_t)(colon - host);
        if (host_len < sizeof(host_only)) {
            memcpy(host_only, host, host_len);
            host_only[host_len] = '\0';
            int parsed = atoi(colon + 1);
            if (parsed > 0 && parsed < 65536) {
                port = parsed;
            }
        } else {
            snprintf(host_only, sizeof(host_only), "%s", host);
        }
    } else {
        snprintf(host_only, sizeof(host_only), "%s", host);
    }

    wchar_t host_w[256];
    wchar_t path_w[2048];
    MultiByteToWideChar(CP_UTF8, 0, host_only, -1, host_w, 256);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, path_w, 2048);

    HINTERNET session = WinHttpOpen(L"RSSAggregator/2.2.1",
                                    WINHTTP_ACCESS_TYPE_NO_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL) {
        return 0;
    }
    HINTERNET connection = WinHttpConnect(session, host_w, (INTERNET_PORT)port, 0);
    if (connection == NULL) {
        WinHttpCloseHandle(session);
        return 0;
    }
    DWORD flags = secure ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connection, L"GET", path_w, NULL,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request == NULL) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return 0;
    }

    if (extra_headers != NULL && *extra_headers) {
        wchar_t headers_w[2048];
        MultiByteToWideChar(CP_UTF8, 0, extra_headers, -1, headers_w, 2048);
        WinHttpAddRequestHeaders(request, headers_w, (DWORD)-1L,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    int ok = 0;
    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL)) {
        DWORD status = 0;
        DWORD status_size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                            WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            ok = 1;
            DWORD total = 0;
            for (;;) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available)) {
                    break;
                }
                if (available == 0) {
                    break;
                }
                char *buffer = (char *)xcalloc(available + 1, 1);
                DWORD read = 0;
                if (!WinHttpReadData(request, buffer, available, &read)) {
                    free(buffer);
                    break;
                }
                if (read == 0) {
                    free(buffer);
                    break;
                }
                sb_append_n(out, buffer, read);
                free(buffer);
                total += read;
                if (total > (DWORD)max_bytes) {
                    break;
                }
            }
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}
#endif

#ifndef _WIN32
/* 非 Windows 平台只支持 http（HTTPS 需要 TLS 库，交给系统级反向代理处理）。 */
static int http_get_plain(const char *url, sb_t *out, int max_bytes)
{
    if (!str_starts(url, "http://")) {
        LOGW("当前平台未内置 TLS，跳过 HTTPS 地址: %s", url);
        return 0;
    }
    const char *host_start = url + strlen("http://");
    const char *path_start = strchr(host_start, '/');
    char host[256];
    if (path_start) {
        size_t len = (size_t)(path_start - host_start);
        if (len >= sizeof(host)) {
            return 0;
        }
        memcpy(host, host_start, len);
        host[len] = '\0';
    } else {
        snprintf(host, sizeof(host), "%s", host_start);
    }
    const char *path = path_start ? path_start : "/";
    (void)max_bytes;
    LOGW("非 Windows 平台的 http 抓取尚未实现: %s%s", host, path);
    return 0;
}
#endif

#ifdef _WIN32
static int http_get_windows(const char *url, sb_t *out, int max_bytes)
{
    return http_get_windows_ex(url, NULL, out, max_bytes);
}
#endif

int http_get_url(const char *url, sb_t *out, int max_bytes)
{
#ifdef _WIN32
    return http_get_windows(url, out, max_bytes);
#else
    return http_get_plain(url, out, max_bytes);
#endif
}

/* GitHub API 需要带上 User-Agent 与 Accept */
int http_get_json(const char *url, sb_t *out, int max_bytes)
{
    static const char *headers =
        "Accept: application/vnd.github+json\r\n"
        "User-Agent: RSSAggregator/2.2.1\r\n";
#ifdef _WIN32
    return http_get_windows_ex(url, headers, out, max_bytes);
#else
    (void)headers;
    return http_get_plain(url, out, max_bytes);
#endif
}


#ifdef _WIN32
/* POST JSON 到指定 URL；用于 OpenAI 兼容接口 */
int http_post_json(const char *url, const char *extra_headers, const char *body, sb_t *out,
                   int max_bytes)
{
    int secure = str_starts(url, "https://") ? 1 : 0;
    const char *host_start = strstr(url, "://");
    if (host_start == NULL) {
        return 0;
    }
    host_start += 3;
    const char *path_start = strchr(host_start, '/');
    char host[256];
    if (path_start) {
        size_t host_len = (size_t)(path_start - host_start);
        if (host_len >= sizeof(host)) {
            return 0;
        }
        memcpy(host, host_start, host_len);
        host[host_len] = '\0';
    } else {
        snprintf(host, sizeof(host), "%s", host_start);
    }
    const char *path = path_start ? path_start : "/";

    char host_only[256];
    int port = secure ? 443 : 80;
    const char *colon = strrchr(host, ':');
    if (colon != NULL) {
        size_t host_len = (size_t)(colon - host);
        if (host_len < sizeof(host_only)) {
            memcpy(host_only, host, host_len);
            host_only[host_len] = '\0';
            int parsed = atoi(colon + 1);
            if (parsed > 0 && parsed < 65536) {
                port = parsed;
            }
        } else {
            snprintf(host_only, sizeof(host_only), "%s", host);
        }
    } else {
        snprintf(host_only, sizeof(host_only), "%s", host);
    }

    wchar_t host_w[256];
    wchar_t path_w[2048];
    MultiByteToWideChar(CP_UTF8, 0, host_only, -1, host_w, 256);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, path_w, 2048);

    HINTERNET session = WinHttpOpen(L"RSSAggregator/2.2.1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == NULL) {
        return 0;
    }
    HINTERNET connection = WinHttpConnect(session, host_w, (INTERNET_PORT)port, 0);
    if (connection == NULL) {
        WinHttpCloseHandle(session);
        return 0;
    }
    HINTERNET request = WinHttpOpenRequest(connection, L"POST", path_w, NULL,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           secure ? WINHTTP_FLAG_SECURE : 0);
    if (request == NULL) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return 0;
    }

    if (extra_headers != NULL && *extra_headers) {
        wchar_t headers_w[2048];
        MultiByteToWideChar(CP_UTF8, 0, extra_headers, -1, headers_w, 2048);
        WinHttpAddRequestHeaders(request, headers_w, (DWORD)-1L,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    int ok = 0;
    DWORD body_len = (DWORD)(body ? strlen(body) : 0);
    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, (LPVOID)body, body_len,
                           body_len, 0) &&
        WinHttpReceiveResponse(request, NULL)) {
        DWORD status = 0;
        DWORD status_size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                            WINHTTP_NO_HEADER_INDEX);
        if (status >= 200 && status < 300) {
            ok = 1;
        }
        DWORD total = 0;
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request, &available) || available == 0) {
                break;
            }
            char *buffer = (char *)xcalloc(available + 1, 1);
            DWORD read = 0;
            if (!WinHttpReadData(request, buffer, available, &read) || read == 0) {
                free(buffer);
                break;
            }
            sb_append_n(out, buffer, read);
            free(buffer);
            total += read;
            if (total > (DWORD)max_bytes) {
                break;
            }
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}
#else
int http_post_json(const char *url, const char *extra_headers, const char *body, sb_t *out,
                   int max_bytes)
{
    (void)url;
    (void)extra_headers;
    (void)body;
    (void)out;
    (void)max_bytes;
    return 0;
}
#endif

/* -------------------------------------------------------------------------- */
/* XML 辅助                                                                   */
/* -------------------------------------------------------------------------- */
static const char *find_ci(const char *haystack, const char *needle)
{
    if (haystack == NULL || needle == NULL || *needle == '\0') {
        return NULL;
    }
    size_t needle_len = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < needle_len && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == needle_len) {
            return p;
        }
    }
    return NULL;
}

/* 取 <tag ...>value</tag> 的内容到 out；成功返回 1。 */
static int extract_tag(const char *start, const char *end, const char *tag,
                       char *out, size_t out_size)
{
    char open_tag[64];
    char close_tag[64];
    snprintf(open_tag, sizeof(open_tag), "<%s", tag);
    snprintf(close_tag, sizeof(close_tag), "</%s>", tag);

    const char *open = find_ci(start, open_tag);
    if (open == NULL || (end && open >= end)) {
        return 0;
    }
    const char *open_end = strchr(open, '>');
    if (open_end == NULL) {
        return 0;
    }
    const char *close = find_ci(open_end + 1, close_tag);
    if (close == NULL || (end && close >= end)) {
        return 0;
    }
    const char *value = open_end + 1;
    size_t len = (size_t)(close - value);
    if (len >= out_size) {
        len = out_size - 1;
    }
    memcpy(out, value, len);
    out[len] = '\0';
    trim_inplace(out);

    /* CDATA 去掉包装 */
    if (str_starts(out, "<![CDATA[")) {
        char *cdata = out + 9;
        char *tail = strstr(cdata, "]]>");
        if (tail) {
            *tail = '\0';
        }
        memmove(out, cdata, strlen(cdata) + 1);
    }
    html_unescape_inplace(out);
    return 1;
}

/* 从属性里取值：<link href="..." /> */
static int extract_href(const char *start, const char *end, const char *tag,
                        char *out, size_t out_size)
{
    char open_tag[64];
    snprintf(open_tag, sizeof(open_tag), "<%s", tag);
    const char *open = find_ci(start, open_tag);
    if (open == NULL || (end && open >= end)) {
        return 0;
    }
    const char *close = strchr(open, '>');
    if (close == NULL) {
        return 0;
    }
    const char *href = find_ci(open, "href=");
    if (href == NULL || href > close) {
        return 0;
    }
    href += 5;
    char quote = *href;
    if (quote != '"' && quote != '\'') {
        return 0;
    }
    href++;
    const char *href_end = strchr(href, quote);
    if (href_end == NULL || href_end > close) {
        return 0;
    }
    size_t len = (size_t)(href_end - href);
    if (len >= out_size) {
        len = out_size - 1;
    }
    memcpy(out, href, len);
    out[len] = '\0';
    html_unescape_inplace(out);
    return 1;
}

/* 粗略去标签，生成摘要 */
static void to_plain(const char *input, char *out, size_t out_size)
{
    size_t written = 0;
    int inside = 0;
    for (const char *p = input; *p && written + 1 < out_size; p++) {
        if (*p == '<') {
            inside = 1;
            continue;
        }
        if (*p == '>') {
            inside = 0;
            continue;
        }
        if (!inside) {
            out[written++] = (*p == '\n' || *p == '\t') ? ' ' : *p;
        }
    }
    out[written] = '\0';
    trim_inplace(out);
    html_unescape_inplace(out);
    utf8_truncate(out, 500);
}

/* -------------------------------------------------------------------------- */
/* 解析与抓取                                                                 */
/* -------------------------------------------------------------------------- */
int parse_feed_into(store_t *store, long source_id, const char *content)
{
    int added = 0;
    const char *cursor = content;

    /* 两种条目容器：RSS 的 item 与 Atom 的 entry */
    for (;;) {
        const char *item = find_ci(cursor, "<item");
        const char *entry = find_ci(cursor, "<entry");
        const char *chosen = NULL;
        const char *container = NULL;
        if (item && entry) {
            if (item < entry) {
                chosen = item;
                container = "</item>";
            } else {
                chosen = entry;
                container = "</entry>";
            }
        } else if (item) {
            chosen = item;
            container = "</item>";
        } else if (entry) {
            chosen = entry;
            container = "</entry>";
        }
        if (chosen == NULL) {
            break;
        }
        const char *item_end = find_ci(chosen, container);
        if (item_end == NULL) {
            break;
        }

        char title[512] = "";
        char link[1000] = "";
        char summary[2048] = "";
        char date_text[128] = "";

        if (!extract_tag(chosen, item_end, "title", title, sizeof(title))) {
            snprintf(title, sizeof(title), "(untitled)");
        }
        if (!extract_tag(chosen, item_end, "link", link, sizeof(link))) {
            /* Atom 常用 <link href="..."/> */
            extract_href(chosen, item_end, "link", link, sizeof(link));
        }
        if (!extract_tag(chosen, item_end, "guid", link, sizeof(link)) && link[0] == '\0') {
            extract_tag(chosen, item_end, "id", link, sizeof(link));
        }
        if (!extract_tag(chosen, item_end, "description", summary, sizeof(summary)) &&
            !extract_tag(chosen, item_end, "summary", summary, sizeof(summary)) &&
            !extract_tag(chosen, item_end, "content", summary, sizeof(summary))) {
            summary[0] = '\0';
        }
        if (!extract_tag(chosen, item_end, "pubDate", date_text, sizeof(date_text)) &&
            !extract_tag(chosen, item_end, "published", date_text, sizeof(date_text)) &&
            !extract_tag(chosen, item_end, "updated", date_text, sizeof(date_text))) {
            date_text[0] = '\0';
        }

        long published = parse_date(date_text);
        if (published <= 0) {
            published = now_epoch();
        }

        char plain[1024];
        to_plain(summary, plain, sizeof(plain));

        if (link[0] == '\0') {
            /* 没有链接的条目跳过：无法去重，也无法阅读 */
            cursor = item_end + strlen(container);
            continue;
        }

        if (store_add_article(store, source_id, title, link, plain, published)) {
            added++;
        }
        cursor = item_end + strlen(container);
    }
    return added;
}

int fetch_source(store_t *store, source_t *source)
{
    sb_t body;
    sb_init(&body);
    if (!http_get_url(source->url, &body, 4 * 1024 * 1024)) {
        LOGW("抓取失败: %s", source->url);
        sb_free(&body);
        return -1;
    }
    int added = parse_feed_into(store, source->id, body.data);
    sb_free(&body);
    source->last_fetched = now_epoch();
    store_save_sources(store);
    if (added > 0) {
        store_save_articles(store);
    }
    LOGI("抓取完成: %s 新增 %d 条", source->name, added);
    return added;
}

int fetch_source_by_id(store_t *store, long source_id)
{
    source_t *source = store_find_source(store, source_id);
    if (source == NULL) {
        return -1;
    }
    return fetch_source(store, source);
}

int fetch_all_due(store_t *store)
{
    int total = 0;
    long now = now_epoch();
    for (size_t i = 0; i < store->source_count; i++) {
        source_t *source = &store->sources[i];
        if (!source->enabled) {
            continue;
        }
        long interval_seconds = (long)(source->interval > 0 ? source->interval : 30) * 60;
        if (source->last_fetched > 0 && now - source->last_fetched < interval_seconds) {
            continue;
        }
        int added = fetch_source(store, source);
        if (added > 0) {
            total += added;
        }
    }
    return total;
}
