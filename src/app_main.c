/* 桌面启动器：起本地服务 → 用 Edge 应用窗口打开界面 → 窗口关闭即退出。
 *
 * 界面是 TypeScript + CSS（ui/ 目录，编译后由 C 服务托管），
 * 窗口使用系统自带的 Edge 运行时，不需要额外安装浏览器框架。
 */
#include "rssagg.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <shellapi.h>
#include <windows.h>

/* WebView2 宿主（webview_host.cpp） */
extern int run_webview_window(const char *url, const char *user_data_dir, int width,
                              int height);
#else
#include <unistd.h>
#endif

static volatile int g_running = 1;

typedef struct {
    store_t *store;
    cfg_t *cfg;
    ai_config_t *ai;
    const char *static_dir;
    int port;
    const char *token;
    int ai_enabled;
} server_arg_t;

static server_arg_t g_server_arg;

static void server_loop(void)
{
    server_run(g_server_arg.store, g_server_arg.cfg, g_server_arg.ai, g_server_arg.static_dir,
               g_server_arg.port, g_server_arg.token, g_server_arg.ai_enabled, &g_running);
}

#ifdef _WIN32
static DWORD WINAPI server_thread_proc(LPVOID param)
{
    (void)param;
    server_loop();
    return 0;
}

static BOOL WINAPI on_console_ctrl(DWORD type)
{
    (void)type;
    g_running = 0;
    return TRUE;
}

/* 找到 Edge 可执行文件；找不到返回 0 */
static int find_edge(char *out, size_t out_size)
{
    static const char *candidates[] = {
        "C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        FILE *probe = fopen(candidates[i], "rb");
        if (probe != NULL) {
            fclose(probe);
            snprintf(out, out_size, "%s", candidates[i]);
            return 1;
        }
    }
    return 0;
}

/* 以应用窗口方式打开界面，返回进程句柄（0 表示失败） */
static HANDLE launch_app_window(const char *url, const char *profile_dir)
{
    char edge[512];
    if (!find_edge(edge, sizeof(edge))) {
        return 0;
    }
    wchar_t edge_w[512];
    wchar_t url_w[800];
    wchar_t profile_w[512];
    MultiByteToWideChar(CP_UTF8, 0, edge, -1, edge_w, 512);
    MultiByteToWideChar(CP_UTF8, 0, url, -1, url_w, 800);
    MultiByteToWideChar(CP_UTF8, 0, profile_dir, -1, profile_w, 512);

    wchar_t command[2600];
    swprintf(command, 2600,
             L"\"%ls\" --app=\"%ls\" --user-data-dir=\"%ls\" --window-size=1280,860 "
             L"--no-first-run --no-default-browser-check",
             edge_w, url_w, profile_w);

    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    memset(&process, 0, sizeof(process));

    if (!CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) {
        return 0;
    }
    CloseHandle(process.hThread);
    return process.hProcess;
}
#endif

int main(int argc, char **argv)
{
    int port = 0;          /* 0 = 由系统分配空闲端口 */
    int headless = 0;      /* --headless: 只起服务，便于自动化测试 */
    const char *config_path = "config.yaml";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            config_path = argv[++i];
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = 1;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("%s %s\n", "RSS Aggregator", rssagg_version());
            return 0;
        } else if (strcmp(argv[i], "--help") == 0) {
            printf("用法: rssagg [--config config.yaml] [--port N] [--headless]\n");
            return 0;
        }
    }

    log_init("rssagg.log", LOG_INFO);

    cfg_t cfg;
    if (!config_load(&cfg, config_path)) {
        fprintf(stderr, "无法读取配置文件: %s\n", config_path);
        return 1;
    }

    store_t store;
    const char *data_dir = config_get(&cfg, "database.data_dir", "data");
    store_init(&store, data_dir);
    ensure_dir(data_dir);
    store_load(&store);

    ai_config_t ai;
    ai_load_config(&ai, &cfg);
    summaries_init(data_dir);

    char token[64];
    random_token(token, sizeof(token));

    char static_dir[512];
    snprintf(static_dir, sizeof(static_dir), "%s", config_get(&cfg, "ui.dir", "ui"));

    g_server_arg.store = &store;
    g_server_arg.cfg = &cfg;
    g_server_arg.ai = &ai;
    g_server_arg.static_dir = static_dir;
    g_server_arg.port = port;
    g_server_arg.token = token;
    g_server_arg.ai_enabled = ai.enabled;

    LOGI("%s %s 启动（C 核心 + TS/CSS 界面，AI %s）", "RSS Aggregator", rssagg_version(),
         ai.enabled ? "已配置" : "未配置");

#ifdef _WIN32
    SetConsoleCtrlHandler(on_console_ctrl, TRUE);
    HANDLE thread = CreateThread(NULL, 0, server_thread_proc, NULL, 0, NULL);
    if (thread) {
        CloseHandle(thread);
    }
#else
    { /* 简单起见，非 Windows 平台在主线程起服务 */ }
#endif

    /* 等服务绑定端口 */
    int waited = 0;
    while (waited < 200 && server_bound_port() == 0) {
#ifdef _WIN32
        Sleep(25);
#else
        usleep(25000);
#endif
        waited++;
    }
    int actual_port = server_bound_port();
    if (actual_port == 0) {
        LOGE("本地服务启动失败");
        config_free(&cfg);
        store_free(&store);
        return 1;
    }

    char url[512];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/?token=%s", actual_port, token);
    printf("%s\n", url);
    fflush(stdout);

#ifdef _WIN32
    if (headless) {
        printf("headless 模式：等待 Ctrl+C\n");
        fflush(stdout);
        while (g_running) {
            Sleep(200);
        }
    } else {
        /* 首选：WebView2 内嵌窗口（不依赖外层浏览器进程） */
        char webview_dir[512];
        snprintf(webview_dir, sizeof(webview_dir), "%s/.webview2", data_dir);
        ensure_dir(webview_dir);
        if (run_webview_window(url, webview_dir, 1280, 860)) {
            g_running = 0;
            summaries_free();
            config_free(&cfg);
            store_free(&store);
            log_close();
            return 0;
        }
        LOGW("WebView2 初始化失败，退回浏览器窗口");

        char profile_dir[512];
        snprintf(profile_dir, sizeof(profile_dir), "%s/.edge-profile", data_dir);
        HANDLE app = launch_app_window(url, profile_dir);
        if (app == 0) {
            wchar_t url_w[512];
            MultiByteToWideChar(CP_UTF8, 0, url, -1, url_w, 512);
            ShellExecuteW(NULL, L"open", url_w, NULL, NULL, SW_SHOWNORMAL);
            printf("已用默认浏览器打开界面，按 Ctrl+C 结束\n");
            fflush(stdout);
            while (g_running) {
                Sleep(200);
            }
        } else {
            WaitForSingleObject(app, INFINITE);
            CloseHandle(app);
        }
    }
#else
    server_loop();
#endif

    g_running = 0;
    summaries_free();
    config_free(&cfg);
    store_free(&store);
    log_close();
    return 0;
}
