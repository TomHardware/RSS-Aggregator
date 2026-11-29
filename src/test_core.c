/* C 单元测试：字符串工具、配置解析、存储读写。 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond, label)                                                       \
    do {                                                                         \
        if (cond) {                                                              \
            g_passed++;                                                          \
            printf("PASS  %s\n", label);                                         \
        } else {                                                                 \
            g_failed++;                                                          \
            printf("FAIL  %s\n", label);                                         \
        }                                                                        \
    } while (0)

static void test_sb(void)
{
    sb_t sb;
    sb_init(&sb);
    sb_append(&sb, "hello");
    sb_appendf(&sb, " %d", 42);
    CHECK(strcmp(sb.data, "hello 42") == 0, "sb_append / sb_appendf");
    sb_free(&sb);

    sb_init(&sb);
    sb_append_escaped(&sb, "<a href=\"x\">&</a>");
    CHECK(strcmp(sb.data, "&lt;a href=&quot;x&quot;&gt;&amp;&lt;/a&gt;") == 0, "HTML 转义");
    sb_free(&sb);

    sb_init(&sb);
    sb_append_json(&sb, "a\"b\\c\n");
    CHECK(strcmp(sb.data, "a\\\"b\\\\c\\n") == 0, "JSON 转义");
    sb_free(&sb);
}

static void test_text(void)
{
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "  padded  ");
    CHECK(strcmp(trim_inplace(buffer), "padded") == 0, "trim");

    strcpy(buffer, "a%20b+c");
    url_decode_inplace(buffer);
    CHECK(strcmp(buffer, "a b c") == 0, "URL 解码");

    strcpy(buffer, "x\\ty\\nz");
    tsv_unescape_inplace(buffer);
    CHECK(strcmp(buffer, "x\ty\nz") == 0, "TSV 反转义");

    sb_t sb;
    sb_init(&sb);
    tsv_escape_append(&sb, "a\tb");
    CHECK(strcmp(sb.data, "a\\tb") == 0, "TSV 转义");
    sb_free(&sb);

    CHECK(utf8_length("中文abc") == 5, "UTF-8 字符计数");
    snprintf(buffer, sizeof(buffer), "%s", "中文测试内容");
    utf8_truncate(buffer, 2);
    CHECK(strcmp(buffer, "中文") == 0, "UTF-8 截断");
}

static void test_config(void)
{
    const char *path = "test_config.yaml";
    FILE *fh = fopen(path, "wb");
    fputs("app:\n  name: \"测试应用\"\n  static_dir: static\n"
          "server:\n  host: \"127.0.0.1\"\n  port: 5099\n"
          "security:\n  trust_proxy_headers: false\n", fh);
    fclose(fh);

    cfg_t cfg;
    int ok = config_load(&cfg, path);
    CHECK(ok == 1, "配置加载");
    CHECK(strcmp(config_get(&cfg, "app.name", ""), "测试应用") == 0, "配置取值（中文）");
    CHECK(config_get_long(&cfg, "server.port", 0) == 5099, "配置整数");
    CHECK(config_get_bool(&cfg, "security.trust_proxy_headers", 1) == 0, "配置布尔");
    CHECK(config_get(&cfg, "missing.key", "fallback") != NULL, "缺失键回退");
    config_free(&cfg);
    remove(path);
}

static void test_store(void)
{
    const char *dir = "test_data";
    mkdir_p(dir);

    store_t store;
    store_init(&store, dir);
    long id = store_add_source(&store, "源A", "http://a.example/feed", "Tech", 30);
    CHECK(id == 1, "新增订阅源 id");
    CHECK(store_add_article(&store, id, "标题", "http://a.example/1", "摘要", 1000) == 1,
          "新增文章");
    CHECK(store_add_article(&store, id, "标题", "http://a.example/1", "摘要", 1000) == 0,
          "链接去重");
    CHECK(store_count_unread(&store) == 1, "未读计数");
    CHECK(store_save_sources(&store) == 1, "保存订阅源");
    CHECK(store_save_articles(&store) == 1, "保存文章");
    store_free(&store);

    store_t reloaded;
    store_init(&reloaded, dir);
    CHECK(store_load(&reloaded) == 1, "重新载入");
    CHECK(reloaded.source_count == 1, "订阅源数量往返");
    CHECK(reloaded.article_count == 1, "文章数量往返");
    CHECK(strcmp(reloaded.sources[0].name, "源A") == 0, "中文名称往返");
    CHECK(strcmp(reloaded.articles[0].title, "标题") == 0, "中文标题往返");
    CHECK(reloaded.next_article_id == 2, "自增 id 恢复");
    store_free(&reloaded);

    remove("test_data/sources.tsv");
    remove("test_data/articles.tsv");
    remove("test_data");
}


static void expect_hex(const uint8_t *data, size_t len, const char *expected, const char *label)
{
    uint8_t digest[32];
    sha256(data, len, digest);
    char hex[65];
    hex_encode(digest, 32, hex, sizeof(hex));
    int ok = strcmp(hex, expected) == 0;
    CHECK(ok, label);
    if (!ok) {
        printf("        got      %s\n        expected %s\n", hex, expected);
    }
}

/* 用标准测试向量验证：只要有一个不对，密码学实现就是错的 */
static void test_crypto(void)
{
    expect_hex((const uint8_t *)"abc", 3,
               "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
               "SHA-256(abc)");
    expect_hex((const uint8_t *)"", 0,
               "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
               "SHA-256(empty)");

    uint8_t mac[32];
    char hex[65];
    hmac_sha256((const uint8_t *)"key", 3,
                (const uint8_t *)"The quick brown fox jumps over the lazy dog", 43, mac);
    hex_encode(mac, 32, hex, sizeof(hex));
    CHECK(strcmp(hex, "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8") == 0,
          "HMAC-SHA256 vector");

    uint8_t out[32];
    pbkdf2_sha256((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 1, out, 32);
    hex_encode(out, 32, hex, sizeof(hex));
    CHECK(strcmp(hex, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b") == 0,
          "PBKDF2 iterations=1");

    pbkdf2_sha256((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 4096, out, 32);
    hex_encode(out, 32, hex, sizeof(hex));
    CHECK(strcmp(hex, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a") == 0,
          "PBKDF2 iterations=4096");

    uint8_t decoded[8];
    size_t decoded_len = 0;
    CHECK(hex_decode("00ff10", decoded, sizeof(decoded), &decoded_len) == 1 &&
              decoded_len == 3 && decoded[1] == 0xff,
          "hex decode");
    CHECK(constant_time_equal((const uint8_t *)"abc", (const uint8_t *)"abc", 3) == 1,
          "constant-time equal (same)");
    CHECK(constant_time_equal((const uint8_t *)"abc", (const uint8_t *)"abd", 3) == 0,
          "constant-time equal (diff)");

    char token1[40], token2[40];
    random_token(token1, sizeof(token1));
    random_token(token2, sizeof(token2));
    CHECK(strlen(token1) == 32 && strcmp(token1, token2) != 0, "random session token");
}


/* OPML 往返：导出后再导入，订阅源数量与地址应一致 */
static void test_opml_roundtrip(void)
{
    const char *dir = "test_opml_data";
    mkdir_p(dir);

    store_t store;
    store_init(&store, dir);
    store_add_source(&store, "源一", "http://one.example/feed", "Tech", 30);
    store_add_source(&store, "源二", "http://two.example/feed", "News", 60);

    const char *path = "test_opml_data/feeds.opml";
    CHECK(opml_export_file(&store, path) == 1, "OPML 导出");
    store_free(&store);

    store_t imported;
    store_init(&imported, dir);
    int count = opml_import_file(&imported, path);
    CHECK(count == 2, "OPML 导入数量");
    CHECK(imported.source_count == 2, "OPML 导入后源数量");
    CHECK(strcmp(imported.sources[0].url, "http://one.example/feed") == 0, "OPML 地址往返");
    CHECK(strcmp(imported.sources[0].name, "源一") == 0, "OPML 中文名称往返");

    /* 再导入一次：应全部跳过重复 */
    int again = opml_import_file(&imported, path);
    CHECK(again == 0 && imported.source_count == 2, "OPML 重复导入跳过");
    store_free(&imported);

    remove("test_opml_data/feeds.opml");
    remove("test_opml_data/sources.tsv");
    remove("test_opml_data/articles.tsv");
    remove("test_opml_data");
}

/* 带 UTF-8 BOM、且首条 id 为 0 的残缺数据：应能读出并修复编号 */
static void test_store_bom_and_bad_id(void)
{
    const char *dir = "test_bom_data";
    mkdir_p(dir);

    FILE *fh = fopen("test_bom_data/sources.tsv", "wb");
    fputs("\xEF\xBB\xBF" "1\t" "源" "\thttp://bom.example/feed\tTech\t30\t1\t0\n", fh);
    fclose(fh);
    fh = fopen("test_bom_data/articles.tsv", "wb");
    fputs("\xEF\xBB\xBF" "0\t" "1\t" "坏 id 的文章" "\thttp://bom.example/1\t" "摘要" "\t1000\t0\t0\n",
          fh);
    fputs("2\t1\t正常文章\thttp://bom.example/2\t摘要\t2000\t1\t0\n", fh);
    fclose(fh);

    store_t store;
    store_init(&store, dir);
    store_load(&store);
    CHECK(store.source_count == 1, "BOM: 订阅源可读");
    CHECK(store.article_count == 2, "BOM: 两篇文章都保留");
    CHECK(store.articles[0].id > 0, "BOM: 坏 id 已修复为正数");
    CHECK(store.articles[0].id != store.articles[1].id, "BOM: 修复后的 id 不冲突");
    store_free(&store);

    remove("test_bom_data/sources.tsv");
    remove("test_bom_data/articles.tsv");
    remove("test_bom_data");
}

int main(void)
{
    test_sb();
    test_crypto();
    test_text();
    test_config();
    test_store();
    test_opml_roundtrip();
    test_store_bom_and_bad_id();
    printf("\n====================================\n");
    printf("PASSED %d  FAILED %d\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
