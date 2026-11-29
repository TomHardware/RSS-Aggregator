/* 命令行入口：抓取、列出、导入导出、生成口令哈希。
 * 桌面界面在 gui.c；这里只做批处理与运维操作，便于脚本化和测试。
 */
#include "rssagg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RSSAGG_VERSION "2.2.0"

static void load_everything(const char *config_path, cfg_t *cfg, store_t *store)
{
    if (!config_load(cfg, config_path)) {
        fprintf(stderr, "无法读取配置文件: %s\n", config_path);
        exit(1);
    }
    const char *data_dir = config_get(cfg, "database.data_dir", "data");
    store_init(store, data_dir);
    ensure_dir(data_dir);
    store_load(store);
}

static void print_help(void)
{
    printf("RSS Aggregator %s (C implementation)\n\n"
           "用法: rssagg-cli [选项]\n\n"
           "  --config <path>          指定配置文件（默认 config.yaml）\n"
           "  --version                显示版本\n"
           "  --fetch                  立即抓取所有到期订阅源\n"
           "  --list [N]               列出最近 N 篇文章（默认 20）\n"
           "  --add-source <名称> <URL>\n"
           "  --import-opml <path>     导入 OPML\n"
           "  --export-opml <path>     导出 OPML\n"
           "  --count                  输出文章/订阅源/未读数量\n"
           "  --hash-password <口令>    生成 auth.password_hash 用的哈希\n"
           "  --selftest               运行内置自检（不访问网络）\n",
           RSSAGG_VERSION);
}

static int command_selftest(void)
{
    /* 纯内存自检：配置解析 + 存储往返 + 密码学向量 */
    cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    const char *config_path = "config.yaml";
    int ok = 1;
    if (config_load(&cfg, config_path)) {
        printf("  config: %s\n", config_get(&cfg, "app.name", "(unnamed)"));
        config_free(&cfg);
    } else {
        printf("  config: skipped (not found)\n");
    }

    store_t store;
    store_init(&store, "data");
    long id = store_add_source(&store, "selftest", "http://selftest.example/feed", "Test", 30);
    store_add_article(&store, id, "selftest article", "http://selftest.example/1", "body", 1000);
    if (store.article_count != 1 || store.source_count != 1) {
        ok = 0;
    }
    store_free(&store);
    printf("  store: %s\n", ok ? "ok" : "failed");

    uint8_t digest[32];
    sha256((const uint8_t *)"abc", 3, digest);
    char hex[65];
    hex_encode(digest, 32, hex, sizeof(hex));
    int crypto_ok = strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0;
    printf("  crypto: %s\n", crypto_ok ? "ok" : "failed");
    return ok && crypto_ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    const char *config_path = "config.yaml";
    const char *command = NULL;
    const char *arg1 = NULL;
    const char *arg2 = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            config_path = argv[++i];
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("%s\n", RSSAGG_VERSION);
            return 0;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help();
            return 0;
        } else if (strcmp(argv[i], "--selftest") == 0) {
            return command_selftest();
        } else if (strcmp(argv[i], "--hash-password") == 0 && i + 1 < argc) {
            char hash[256];
            auth_make_hash(argv[++i], 200000, hash, sizeof(hash));
            printf("%s\n", hash);
            return 0;
        } else if (command == NULL) {
            command = argv[i];
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                arg1 = argv[++i];
            }
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                arg2 = argv[++i];
            }
        }
    }

    if (command == NULL) {
        print_help();
        return 0;
    }

    cfg_t cfg;
    store_t store;
    load_everything(config_path, &cfg, &store);
    int exit_code = 0;

    if (strcmp(command, "--fetch") == 0) {
        int added = fetch_all_due(&store);
        printf("新增 %d 篇\n", added);
    } else if (strcmp(command, "--list") == 0) {
        size_t limit = arg1 ? (size_t)atoi(arg1) : 20;
        printf("%-6s %-8s %-30s %s\n", "id", "read", "title", "link");
        size_t emitted = 0;
        for (size_t i = store.article_count; i > 0 && emitted < limit; i--) {
            const article_t *art = &store.articles[i - 1];
            printf("%-6ld %-8s %-30.30s %s\n", art->id, art->read ? "yes" : "no",
                   art->title, art->link);
            emitted++;
        }
        printf("\n共 %zu 篇，未读 %ld\n", store.article_count, store_count_unread(&store));
    } else if (strcmp(command, "--add-source") == 0) {
        if (arg1 == NULL || arg2 == NULL) {
            fprintf(stderr, "用法: --add-source <名称> <URL>\n");
            exit_code = 2;
        } else {
            long id = store_add_source(&store, arg1, arg2, "General", 30);
            printf("已添加，id=%ld\n", id);
        }
    } else if (strcmp(command, "--import-opml") == 0) {
        if (arg1 == NULL) {
            fprintf(stderr, "用法: --import-opml <path>\n");
            exit_code = 2;
        } else {
            int imported = opml_import_file(&store, arg1);
            printf("导入 %d 个订阅源\n", imported);
            exit_code = imported < 0 ? 1 : 0;
        }
    } else if (strcmp(command, "--export-opml") == 0) {
        if (arg1 == NULL) {
            fprintf(stderr, "用法: --export-opml <path>\n");
            exit_code = 2;
        } else {
            exit_code = opml_export_file(&store, arg1) ? 0 : 1;
            printf(exit_code == 0 ? "已导出\n" : "导出失败\n");
        }
    } else if (strcmp(command, "--check-update") == 0) {
        update_info_t info;
        int reachable = update_check(&info);
        printf("当前版本: %s\n", info.current);
        printf("仓库地址: %s\n", update_repo_url());
        if (reachable) {
            printf("最新版本: %s\n", info.latest);
            printf("%s\n", info.message);
            if (info.url[0]) {
                printf("下载页: %s\n", info.url);
            }
        } else {
            printf("%s\n", info.message);
        }
        exit_code = reachable ? 0 : 1;
    } else if (strcmp(command, "--count") == 0) {
        printf("articles=%zu sources=%zu unread=%ld\n", store.article_count,
               store.source_count, store_count_unread(&store));
    } else {
        fprintf(stderr, "未知命令: %s\n", command);
        exit_code = 2;
    }

    store_free(&store);
    config_free(&cfg);
    return exit_code;
}
