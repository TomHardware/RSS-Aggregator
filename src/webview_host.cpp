/* WebView2 内嵌窗口宿主。
 *
 * 这是整个工程里唯一的 C++ 文件：WebView2 的 COM 接口用 C++ 实现最省事，
 * 业务逻辑仍然全部在 C 侧。对外只暴露一个 C 函数：
 *
 *     int run_webview_window(const char *url, const char *user_data_dir, int width, int height);
 *
 * 返回 1 表示窗口正常展示并已关闭，0 表示初始化失败（调用方可退回其它外壳）。
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <objbase.h>

#include <string>

#include "WebView2.h"

namespace {

HWND g_hwnd = nullptr;
ICoreWebView2Controller *g_controller = nullptr;
std::wstring g_start_url;

/* ---- 控制器创建回调 ------------------------------------------------------ */
class ControllerHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
public:
    ControllerHandler() : refs_(1) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr) {
            return E_POINTER;
        }
        if (iid == IID_IUnknown ||
            iid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) {
            *object =
                static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }

    ULONG STDMETHODCALLTYPE Release() override
    {
        LONG count = InterlockedDecrement(&refs_);
        if (count == 0) {
            delete this;
        }
        return (ULONG)count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Controller *controller) override
    {
        if (FAILED(result) || controller == nullptr) {
            OutputDebugStringW(L"[rssagg] WebView2 controller creation failed\n");
            if (g_hwnd != nullptr) {
                PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
            }
            return S_OK;
        }
        controller->AddRef();
        g_controller = controller;

        RECT bounds;
        GetClientRect(g_hwnd, &bounds);
        controller->put_Bounds(bounds);
        controller->put_IsVisible(TRUE);

        ICoreWebView2 *webview = nullptr;
        if (SUCCEEDED(controller->get_CoreWebView2(&webview)) && webview != nullptr) {
            webview->Navigate(g_start_url.c_str());
            webview->Release();
        }
        return S_OK;
    }

private:
    ~ControllerHandler() = default;
    LONG refs_;
};

/* ---- 环境创建回调 -------------------------------------------------------- */
class EnvHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
public:
    EnvHandler() : refs_(1) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr) {
            return E_POINTER;
        }
        if (iid == IID_IUnknown ||
            iid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) {
            *object =
                static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }

    ULONG STDMETHODCALLTYPE Release() override
    {
        LONG count = InterlockedDecrement(&refs_);
        if (count == 0) {
            delete this;
        }
        return (ULONG)count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Environment *environment) override
    {
        if (FAILED(result) || environment == nullptr) {
            OutputDebugStringW(L"[rssagg] WebView2 environment creation failed\n");
            if (g_hwnd != nullptr) {
                PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
            }
            return S_OK;
        }
        ControllerHandler *handler = new ControllerHandler();
        HRESULT hr = environment->CreateCoreWebView2Controller(g_hwnd, handler);
        handler->Release();
        if (FAILED(hr) && g_hwnd != nullptr) {
            PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        }
        return S_OK;
    }

private:
    ~EnvHandler() = default;
    LONG refs_;
};

/* ---- 窗口过程 ------------------------------------------------------------ */
LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg) {
    case WM_SIZE:
        if (g_controller != nullptr) {
            RECT bounds;
            GetClientRect(hwnd, &bounds);
            g_controller->put_Bounds(bounds);
        }
        return 0;
    case WM_SETFOCUS:
        if (g_controller != nullptr) {
            g_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_controller != nullptr) {
            g_controller->Close();
            g_controller->Release();
            g_controller = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

} // namespace

extern "C" int run_webview_window(const char *url, const char *user_data_dir, int width,
                                  int height)
{
    if (url == nullptr || *url == '\0') {
        return 0;
    }

    int url_len = MultiByteToWideChar(CP_UTF8, 0, url, -1, nullptr, 0);
    if (url_len <= 1) {
        return 0;
    }
    {
        std::wstring buffer((size_t)url_len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, url, -1, &buffer[0], url_len);
        g_start_url = buffer.c_str();
    }

    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) {
        return 0;
    }

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(247, 247, 250));
    wc.lpszClassName = L"RssAggWebView";
    RegisterClassW(&wc);

    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    if (width <= 0 || width > screen_w) {
        width = screen_w > 1280 ? 1280 : (screen_w > 160 ? screen_w - 80 : 1024);
    }
    if (height <= 0 || height > screen_h) {
        height = screen_h > 860 ? 860 : (screen_h > 160 ? screen_h - 80 : 700);
    }

    g_hwnd = CreateWindowExW(0, L"RssAggWebView", L"RSS Aggregator",
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             width, height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (g_hwnd == nullptr) {
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        return 0;
    }

    std::wstring user_data;
    if (user_data_dir != nullptr && *user_data_dir) {
        int dir_len = MultiByteToWideChar(CP_UTF8, 0, user_data_dir, -1, nullptr, 0);
        if (dir_len > 1) {
            std::wstring buffer((size_t)dir_len, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, user_data_dir, -1, &buffer[0], dir_len);
            user_data = buffer.c_str();
        }
    }

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, user_data.empty() ? nullptr : user_data.c_str(), nullptr, new EnvHandler());
    if (FAILED(hr)) {
        OutputDebugStringW(L"[rssagg] CreateCoreWebView2EnvironmentWithOptions failed\n");
        DestroyWindow(g_hwnd);
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        return 0;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return 1;
}
