/* 原生桌面界面（Win32，自绘）。
 *
 * 视觉目标：浅色背景、白色卡片、充足留白、单一强调色，
 * 参考 DeepSeek 官网的克制风格。所有控件自绘，避免系统默认外观。
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include "rssagg.h"

#include <commctrl.h>
#include <commdlg.h>
#include <windowsx.h>
#include <shellapi.h>
#include <windows.h>

/* -------------------------------------------------------------------------- */
/* 配色与尺寸                                                                 */
/* -------------------------------------------------------------------------- */
#define COLOR_BG RGB(247, 247, 250)
#define COLOR_CARD RGB(255, 255, 255)
#define COLOR_BORDER RGB(229, 231, 235)
#define COLOR_TEXT RGB(17, 24, 39)
#define COLOR_MUTED RGB(107, 114, 128)
#define COLOR_ACCENT RGB(91, 91, 214)
#define COLOR_ACCENT_SOFT RGB(238, 240, 255)
#define COLOR_SELECTED RGB(238, 240, 255)

#define HEADER_HEIGHT 84
#define TOOLBAR_HEIGHT 52
#define ROW_HEIGHT 66
#define PAD 20

#define ID_LIST 1001
#define ID_DETAIL 1002
#define ID_SEARCH 1003
#define ID_BTN_REFRESH 1011
#define ID_BTN_ADD 1012
#define ID_BTN_UPDATE 1013
#define ID_BTN_ALL 1014
#define ID_BTN_UNREAD 1015
#define ID_BTN_STARRED 1016

#define IDM_ADD_FEED 2001
#define IDM_REFRESH 2002
#define IDM_EXIT 2003
#define IDM_VIEW_ALL 2011
#define IDM_VIEW_UNREAD 2012
#define IDM_VIEW_STARRED 2013
#define IDM_MARK_READ 2021
#define IDM_BOOKMARK 2022
#define IDM_OPEN 2023
#define IDM_ABOUT 2031
#define IDM_CHECK_UPDATE 2032
#define IDM_OPML_IMPORT 2041
#define IDM_OPML_EXPORT 2042
#define IDM_MARK_ALL_READ 2043

#define WM_APP_FETCH_DONE (WM_APP + 1)
#define WM_APP_UPDATE_DONE (WM_APP + 2)

typedef struct {
    cfg_t cfg;
    store_t store;
    char data_dir[512];
    int filter;
    char search_text[256];
    long selected_id;
    int hover_row;
    int scroll;
    const article_t **visible;
    size_t visible_count;
    wchar_t status_text[256];

    HWND main;
    HWND list;
    HWND detail;
    HWND search;
    HWND btn_refresh;
    HWND btn_add;
    HWND btn_update;
    HWND btn_all;
    HWND btn_unread;
    HWND btn_starred;
    HWND status;

    HFONT font_title;
    HFONT font_sub;
    HFONT font_row;
    HFONT font_row_bold;
    HFONT font_meta;
    HFONT font_body;
    HFONT font_btn;
} gui_t;

static gui_t g_gui;
static int g_fetching = 0;

/* 截图（--screenshot） */
static wchar_t g_screenshot_path[260];
static int g_screenshot_requested;
static int save_window_bmp(HWND hwnd, const wchar_t *path);

/* -------------------------------------------------------------------------- */
/* UTF-8 ↔ UTF-16                                                            */
/* -------------------------------------------------------------------------- */
static void to_wide(const char *text, wchar_t *out, size_t out_count)
{
    if (out_count == 0) {
        return;
    }
    if (text == NULL) {
        out[0] = L'\0';
        return;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, out, (int)out_count) == 0) {
        out[0] = L'\0';
    }
}

static void to_utf8(const wchar_t *text, char *out, size_t out_count)
{
    if (out_count == 0) {
        return;
    }
    if (text == NULL || WideCharToMultiByte(CP_UTF8, 0, text, -1, out, (int)out_count, NULL,
                                            NULL) == 0) {
        out[0] = '\0';
    }
}

/* -------------------------------------------------------------------------- */
/* 数据筛选                                                                   */
/* -------------------------------------------------------------------------- */
static int article_visible(const article_t *art, int filter, const char *search)
{
    if (filter == 1 && art->read) {
        return 0;
    }
    if (filter == 2 && !art->bookmarked) {
        return 0;
    }
    if (search && *search) {
        if (!str_contains(art->title, search) && !str_contains(art->summary, search)) {
            return 0;
        }
    }
    return 1;
}

static int compare_articles(const void *a, const void *b)
{
    const article_t *left = *(const article_t *const *)a;
    const article_t *right = *(const article_t *const *)b;
    if (left->published != right->published) {
        return left->published > right->published ? -1 : 1;
    }
    return left->id > right->id ? -1 : 1;
}

static void rebuild_visible(gui_t *gui)
{
    free(gui->visible);
    gui->visible = (const article_t **)xcalloc(
        gui->store.article_count ? gui->store.article_count : 1, sizeof(article_t *));
    gui->visible_count = 0;
    for (size_t i = 0; i < gui->store.article_count; i++) {
        if (article_visible(&gui->store.articles[i], gui->filter, gui->search_text)) {
            gui->visible[gui->visible_count++] = &gui->store.articles[i];
        }
    }
    qsort(gui->visible, gui->visible_count, sizeof(article_t *), compare_articles);
    if (gui->scroll > (int)gui->visible_count - 1) {
        gui->scroll = 0;
    }
}

static void update_search(gui_t *gui)
{
    wchar_t wide[256];
    GetWindowTextW(gui->search, wide, 256);
    to_utf8(wide, gui->search_text, sizeof(gui->search_text));
    rebuild_visible(gui);
}

static void update_status(gui_t *gui)
{
    swprintf(gui->status_text, 256, L"%zu 篇 · 未读 %ld · 共 %zu 个订阅源",
             gui->visible_count, store_count_unread(&gui->store), gui->store.source_count);
    InvalidateRect(gui->main, NULL, TRUE);
}

static void refresh_all(gui_t *gui)
{
    update_search(gui);
    InvalidateRect(gui->list, NULL, TRUE);
    InvalidateRect(gui->detail, NULL, TRUE);
    update_status(gui);
}

/* -------------------------------------------------------------------------- */
/* 选中与详情                                                                 */
/* -------------------------------------------------------------------------- */
static void select_article(gui_t *gui, long article_id)
{
    gui->selected_id = article_id;
    article_t *art = store_find_article(&gui->store, article_id);
    if (art != NULL && !art->read) {
        art->read = 1;
        store_save_articles(&gui->store);
    }
    InvalidateRect(gui->list, NULL, TRUE);
    InvalidateRect(gui->detail, NULL, TRUE);
    update_status(gui);
}

static int selected_index(gui_t *gui)
{
    for (size_t i = 0; i < gui->visible_count; i++) {
        if (gui->visible[i]->id == gui->selected_id) {
            return (int)i;
        }
    }
    return -1;
}

static void move_selection(gui_t *gui, int delta)
{
    int index = selected_index(gui);
    if (index < 0) {
        index = 0;
    } else {
        index += delta;
    }
    if (index < 0) {
        index = 0;
    }
    if (index >= (int)gui->visible_count) {
        index = (int)gui->visible_count - 1;
    }
    if (index >= 0 && index < (int)gui->visible_count) {
        select_article(gui, gui->visible[index]->id);
        /* 保证选中项可见 */
        RECT rect;
        GetClientRect(gui->list, &rect);
        int rows = (rect.bottom - rect.top) / ROW_HEIGHT;
        if (index < gui->scroll) {
            gui->scroll = index;
        } else if (index >= gui->scroll + rows) {
            gui->scroll = index - rows + 1;
        }
        InvalidateRect(gui->list, NULL, TRUE);
    }
}

/* -------------------------------------------------------------------------- */
/* 自绘：文章列表                                                             */
/* -------------------------------------------------------------------------- */
static void draw_rounded_rect(HDC dc, RECT rect, COLORREF fill, COLORREF border, int radius)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(brush);
    DeleteObject(pen);
}

static void draw_text_ellipsis(HDC dc, const wchar_t *text, RECT rect, UINT format)
{
    DrawTextW(dc, text, -1, &rect, format | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static LRESULT CALLBACK list_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    gui_t *gui = &g_gui;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HBRUSH background = CreateSolidBrush(COLOR_CARD);
        FillRect(dc, &client, background);
        DeleteObject(background);

        SetBkMode(dc, TRANSPARENT);
        int rows = (client.bottom - client.top) / ROW_HEIGHT + 1;

        if (gui->visible_count == 0) {
            SelectObject(dc, gui->font_sub);
            SetTextColor(dc, COLOR_MUTED);
            RECT empty = client;
            empty.top += 40;
            DrawTextW(dc, L"这里还没有文章。点击右上角「添加订阅源」开始。", -1, &empty,
                      DT_CENTER | DT_TOP | DT_NOPREFIX);
            EndPaint(hwnd, &ps);
            return 0;
        }

        for (int i = 0; i < rows; i++) {
            int index = gui->scroll + i;
            if (index >= (int)gui->visible_count) {
                break;
            }
            const article_t *art = gui->visible[index];
            RECT row;
            row.left = 0;
            row.right = client.right;
            row.top = i * ROW_HEIGHT;
            row.bottom = row.top + ROW_HEIGHT;

            int selected = (art->id == gui->selected_id);
            if (selected) {
                HBRUSH highlight = CreateSolidBrush(COLOR_SELECTED);
                FillRect(dc, &row, highlight);
                DeleteObject(highlight);
                RECT bar = row;
                bar.right = 3;
                HBRUSH accent = CreateSolidBrush(COLOR_ACCENT);
                FillRect(dc, &bar, accent);
                DeleteObject(accent);
            }

            /* 未读圆点 */
            int text_left = PAD;
            if (!art->read) {
                HBRUSH dot = CreateSolidBrush(COLOR_ACCENT);
                HGDIOBJ old = SelectObject(dc, dot);
                Ellipse(dc, PAD, row.top + 28, PAD + 7, row.top + 35);
                SelectObject(dc, old);
                DeleteObject(dot);
                text_left = PAD + 16;
            }

            /* 标题 */
            wchar_t title[512];
            to_wide(art->title, title, 512);
            RECT title_rect;
            title_rect.left = text_left;
            title_rect.right = row.right - 40;
            title_rect.top = row.top + 12;
            title_rect.bottom = row.top + 34;
            SelectObject(dc, gui->font_row_bold);
            SetTextColor(dc, COLOR_TEXT);
            draw_text_ellipsis(dc, title, title_rect, DT_LEFT | DT_SINGLELINE);

            /* 来源 · 时间 */
            const source_t *src = store_find_source(&gui->store, art->source_id);
            char when_utf8[64];
            format_time(art->published, when_utf8, sizeof(when_utf8));
            wchar_t meta[300];
            if (src) {
                wchar_t name[200];
                to_wide(src->name, name, 200);
                wchar_t when[64];
                to_wide(when_utf8, when, 64);
                swprintf(meta, 300, L"%ls · %ls", name, when);
            } else {
                to_wide(when_utf8, meta, 300);
            }
            RECT meta_rect;
            meta_rect.left = text_left;
            meta_rect.right = row.right - 40;
            meta_rect.top = row.top + 36;
            meta_rect.bottom = row.top + 56;
            SelectObject(dc, gui->font_meta);
            SetTextColor(dc, COLOR_MUTED);
            draw_text_ellipsis(dc, meta, meta_rect, DT_LEFT | DT_SINGLELINE);

            /* 收藏星标 */
            if (art->bookmarked) {
                SelectObject(dc, gui->font_row);
                SetTextColor(dc, RGB(245, 158, 11));
                RECT star = row;
                star.right -= PAD;
                star.left = star.right - 20;
                DrawTextW(dc, L"★", -1, &star, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }

            /* 分隔线 */
            HPEN divider = CreatePen(PS_SOLID, 1, RGB(243, 244, 246));
            HGDIOBJ old_pen = SelectObject(dc, divider);
            MoveToEx(dc, PAD, row.bottom - 1, NULL);
            LineTo(dc, row.right - PAD, row.bottom - 1);
            SelectObject(dc, old_pen);
            DeleteObject(divider);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int y = GET_Y_LPARAM(lparam);
        int index = gui->scroll + y / ROW_HEIGHT;
        if (index >= 0 && index < (int)gui->visible_count) {
            select_article(gui, gui->visible[index]->id);
        }
        SetFocus(hwnd);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        gui->scroll -= delta / WHEEL_DELTA * 3;
        if (gui->scroll < 0) {
            gui->scroll = 0;
        }
        if (gui->scroll > (int)gui->visible_count - 1) {
            gui->scroll = (int)gui->visible_count > 0 ? (int)gui->visible_count - 1 : 0;
        }
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    case WM_KEYDOWN: {
        if (wparam == VK_DOWN) {
            move_selection(gui, 1);
            return 0;
        }
        if (wparam == VK_UP) {
            move_selection(gui, -1);
            return 0;
        }
        if (wparam == VK_RETURN) {
            PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_OPEN, 0);
            return 0;
        }
        if (wparam == VK_SPACE) {
            PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_MARK_READ, 0);
            return 0;
        }
        if (wparam == 'B' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_BOOKMARK, 0);
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

/* -------------------------------------------------------------------------- */
/* 自绘：正文详情                                                             */
/* -------------------------------------------------------------------------- */
static int detail_scroll = 0;

static LRESULT CALLBACK detail_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    gui_t *gui = &g_gui;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HBRUSH background = CreateSolidBrush(COLOR_CARD);
        FillRect(dc, &client, background);
        DeleteObject(background);
        SetBkMode(dc, TRANSPARENT);

        article_t *art = gui->selected_id > 0
                             ? store_find_article(&gui->store, gui->selected_id)
                             : NULL;
        if (art == NULL) {
            SelectObject(dc, gui->font_sub);
            SetTextColor(dc, COLOR_MUTED);
            RECT hint = client;
            hint.top = 60;
            DrawTextW(dc, L"选择左侧文章查看内容", -1, &hint, DT_CENTER | DT_TOP | DT_NOPREFIX);
            EndPaint(hwnd, &ps);
            return 0;
        }

        int left = 32;
        int right = client.right - 32;
        int y = 28 - detail_scroll;

        /* 来源与时间 */
        const source_t *src = store_find_source(&gui->store, art->source_id);
        char when_utf8[64];
        format_time(art->published, when_utf8, sizeof(when_utf8));
        wchar_t meta[300];
        if (src) {
            wchar_t name[200];
            to_wide(src->name, name, 200);
            wchar_t when[64];
            to_wide(when_utf8, when, 64);
            swprintf(meta, 300, L"%ls · %ls", name, when);
        } else {
            to_wide(when_utf8, meta, 300);
        }
        SelectObject(dc, gui->font_meta);
        SetTextColor(dc, COLOR_ACCENT);
        RECT meta_rect = {left, y, right, y + 20};
        DrawTextW(dc, meta, -1, &meta_rect, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        y += 26;

        /* 标题 */
        wchar_t title[512];
        to_wide(art->title, title, 512);
        SelectObject(dc, gui->font_title);
        SetTextColor(dc, COLOR_TEXT);
        RECT title_rect = {left, y, right, y + 200};
        int title_height = DrawTextW(dc, title, -1, &title_rect,
                                     DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        DrawTextW(dc, title, -1, &title_rect, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        y += title_height + 16;

        /* 分隔线 */
        HPEN divider = CreatePen(PS_SOLID, 1, COLOR_BORDER);
        HGDIOBJ old_pen = SelectObject(dc, divider);
        MoveToEx(dc, left, y, NULL);
        LineTo(dc, right, y);
        SelectObject(dc, old_pen);
        DeleteObject(divider);
        y += 18;

        /* 摘要 */
        wchar_t summary[2000];
        to_wide(art->summary[0] ? art->summary : "(这篇没有摘要，点下方按钮阅读原文)", summary, 2000);
        SelectObject(dc, gui->font_body);
        SetTextColor(dc, RGB(55, 65, 81));
        RECT body_rect = {left, y, right, client.bottom - 80};
        DrawTextW(dc, summary, -1, &body_rect, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

        /* 底部链接提示 */
        SelectObject(dc, gui->font_meta);
        SetTextColor(dc, COLOR_MUTED);
        RECT footer = {left, client.bottom - 46, right, client.bottom - 20};
        DrawTextW(dc, L"按 Enter 打开原文 · 空格切换已读 · Ctrl+B 收藏", -1, &footer,
                  DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        detail_scroll -= delta / WHEEL_DELTA * 40;
        if (detail_scroll < 0) {
            detail_scroll = 0;
        }
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_OPEN, 0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

/* -------------------------------------------------------------------------- */
/* 按钮（自绘）                                                               */
/* -------------------------------------------------------------------------- */
static LRESULT CALLBACK button_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HBRUSH parent_bg = CreateSolidBrush(COLOR_BG);
        FillRect(dc, &client, parent_bg);
        DeleteObject(parent_bg);

        int id = GetDlgCtrlID(hwnd);
        int primary = (id == ID_BTN_REFRESH);
        int active = 0;
        if (id == ID_BTN_ALL) {
            active = (g_gui.filter == 0);
        } else if (id == ID_BTN_UNREAD) {
            active = (g_gui.filter == 1);
        } else if (id == ID_BTN_STARRED) {
            active = (g_gui.filter == 2);
        }
        RECT body = client;
        body.left += 2;
        body.top += 2;
        body.right -= 2;
        body.bottom -= 2;
        if (active) {
            draw_rounded_rect(dc, body, COLOR_ACCENT_SOFT, COLOR_ACCENT_SOFT, 14);
        } else {
            draw_rounded_rect(dc, body, primary ? COLOR_ACCENT : COLOR_CARD,
                              primary ? COLOR_ACCENT : COLOR_BORDER, 14);
        }

        wchar_t text[64];
        GetWindowTextW(hwnd, text, 64);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, g_gui.font_btn);
        SetTextColor(dc, primary ? RGB(255, 255, 255)
                                 : (active ? COLOR_ACCENT : COLOR_TEXT));
        DrawTextW(dc, text, -1, &client, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

/* -------------------------------------------------------------------------- */
/* 添加订阅源                                                                 */
/* -------------------------------------------------------------------------- */
typedef struct {
    HWND name;
    HWND url;
    int done;
    wchar_t name_text[200];
    wchar_t url_text[500];
} add_feed_t;

static LRESULT CALLBACK add_feed_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    add_feed_t *state = (add_feed_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_COMMAND && state != NULL) {
        if (LOWORD(wparam) == IDOK) {
            GetWindowTextW(state->name, state->name_text, 200);
            GetWindowTextW(state->url, state->url_text, 500);
            state->done = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static int ask_feed(HWND owner, wchar_t *name_out, wchar_t *url_out)
{
    add_feed_t state;
    memset(&state, 0, sizeof(state));

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = add_feed_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hbrBackground = CreateSolidBrush(COLOR_CARD);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"RssAggAddFeed";
    RegisterClassW(&wc);

    RECT owner_rect;
    GetWindowRect(owner, &owner_rect);
    int width = 480, height = 240;
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RssAggAddFeed", L"添加订阅源",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, width, height, owner,
                                NULL, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)&state);

    CreateWindowW(L"STATIC", L"名称", WS_CHILD | WS_VISIBLE, 20, 22, 60, 20, hwnd, NULL, NULL, NULL);
    state.name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 90, 20,
                                 350, 26, hwnd, (HMENU)100, NULL, NULL);
    CreateWindowW(L"STATIC", L"订阅地址", WS_CHILD | WS_VISIBLE, 20, 64, 66, 20, hwnd, NULL, NULL,
                  NULL);
    state.url = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"https://",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 90, 62, 350,
                                26, hwnd, (HMENU)101, NULL, NULL);
    CreateWindowW(L"BUTTON", L"添加", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 210,
                  120, 100, 32, hwnd, (HMENU)IDOK, NULL, NULL);
    CreateWindowW(L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 320, 120, 100, 32, hwnd,
                  (HMENU)IDCANCEL, NULL, NULL);

    ShowWindow(hwnd, SW_SHOW);
    SetFocus(state.name);

    MSG msg;
    while (IsWindow(hwnd) && GetMessageW(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            break;
        }
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (state.done) {
        wcscpy(name_out, state.name_text);
        wcscpy(url_out, state.url_text);
        return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* 后台任务                                                                   */
/* -------------------------------------------------------------------------- */
static DWORD WINAPI fetch_thread(LPVOID param)
{
    int added = fetch_all_due(&g_gui.store);
    PostMessageW((HWND)param, WM_APP_FETCH_DONE, (WPARAM)added, 0);
    return 0;
}

static void start_fetch(HWND hwnd)
{
    if (g_fetching) {
        return;
    }
    g_fetching = 1;
    swprintf(g_gui.status_text, 256, L"正在刷新订阅源…");
    InvalidateRect(g_gui.status, NULL, TRUE);
    HANDLE thread = CreateThread(NULL, 0, fetch_thread, hwnd, 0, NULL);
    if (thread) {
        CloseHandle(thread);
    } else {
        g_fetching = 0;
    }
}

typedef struct {
    HWND hwnd;
} update_arg_t;

static DWORD WINAPI update_thread(LPVOID param)
{
    update_info_t *info = (update_info_t *)xcalloc(1, sizeof(update_info_t));
    update_check(info);
    PostMessageW(((update_arg_t *)param)->hwnd, WM_APP_UPDATE_DONE, (WPARAM)info, 0);
    return 0;
}

static void start_update_check(HWND hwnd)
{
    update_arg_t *arg = (update_arg_t *)xcalloc(1, sizeof(update_arg_t));
    arg->hwnd = hwnd;
    HANDLE thread = CreateThread(NULL, 0, update_thread, arg, 0, NULL);
    if (thread) {
        CloseHandle(thread);
    } else {
        free(arg);
    }
}

/* -------------------------------------------------------------------------- */
/* 命令                                                                       */
/* -------------------------------------------------------------------------- */
static void do_add_feed(HWND hwnd)
{
    wchar_t name[200];
    wchar_t url[500];
    if (!ask_feed(hwnd, name, url)) {
        return;
    }
    char name_utf8[200];
    char url_utf8[500];
    to_utf8(name, name_utf8, sizeof(name_utf8));
    to_utf8(url, url_utf8, sizeof(url_utf8));
    if (name_utf8[0] == '\0' || url_utf8[0] == '\0') {
        MessageBoxW(hwnd, L"名称和地址都不能为空。", L"添加订阅源", MB_ICONWARNING);
        return;
    }
    store_add_source(&g_gui.store, name_utf8, url_utf8, "General", 30);
    refresh_all(&g_gui);
    start_fetch(hwnd);
}

static void do_open_original(HWND hwnd)
{
    article_t *art = store_find_article(&g_gui.store, g_gui.selected_id);
    if (art == NULL || art->link[0] == '\0') {
        return;
    }
    wchar_t link[1000];
    to_wide(art->link, link, 1000);
    ShellExecuteW(hwnd, L"open", link, NULL, NULL, SW_SHOWNORMAL);
}

static void do_toggle_read(void)
{
    article_t *art = store_find_article(&g_gui.store, g_gui.selected_id);
    if (art) {
        art->read = !art->read;
        store_save_articles(&g_gui.store);
        refresh_all(&g_gui);
    }
}

static void do_toggle_bookmark(void)
{
    article_t *art = store_find_article(&g_gui.store, g_gui.selected_id);
    if (art) {
        art->bookmarked = !art->bookmarked;
        store_save_articles(&g_gui.store);
        refresh_all(&g_gui);
    }
}

static void do_import_opml(HWND hwnd)
{
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    wchar_t path[MAX_PATH] = L"";
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"OPML (*.opml)\0*.opml\0All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) {
        return;
    }
    char path_utf8[MAX_PATH * 4];
    to_utf8(path, path_utf8, sizeof(path_utf8));
    int imported = opml_import_file(&g_gui.store, path_utf8);
    wchar_t message[256];
    swprintf(message, 256, L"已导入 %d 个订阅源。", imported);
    MessageBoxW(hwnd, message, L"OPML 导入", MB_ICONINFORMATION);
    refresh_all(&g_gui);
}

static void do_export_opml(HWND hwnd)
{
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    wchar_t path[MAX_PATH] = L"feeds.opml";
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"OPML (*.opml)\0*.opml\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&ofn)) {
        return;
    }
    char path_utf8[MAX_PATH * 4];
    to_utf8(path, path_utf8, sizeof(path_utf8));
    if (opml_export_file(&g_gui.store, path_utf8)) {
        MessageBoxW(hwnd, L"已导出。", L"OPML 导出", MB_ICONINFORMATION);
    } else {
        MessageBoxW(hwnd, L"导出失败。", L"OPML 导出", MB_ICONERROR);
    }
}

/* -------------------------------------------------------------------------- */
/* 菜单与布局                                                                 */
/* -------------------------------------------------------------------------- */
static HMENU build_menu(void)
{
    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_ADD_FEED, L"添加订阅源(&A)\tCtrl+N");
    AppendMenuW(file, MF_STRING, IDM_REFRESH, L"立即刷新(&R)\tF5");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_OPML_IMPORT, L"导入 OPML…");
    AppendMenuW(file, MF_STRING, IDM_OPML_EXPORT, L"导出 OPML…");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"退出(&X)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)file, L"文件(&F)");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_VIEW_ALL, L"全部(&A)\tCtrl+1");
    AppendMenuW(view, MF_STRING, IDM_VIEW_UNREAD, L"未读(&U)\tCtrl+2");
    AppendMenuW(view, MF_STRING, IDM_VIEW_STARRED, L"收藏(&S)\tCtrl+3");
    AppendMenuW(view, MF_SEPARATOR, 0, NULL);
    AppendMenuW(view, MF_STRING, IDM_MARK_ALL_READ, L"全部标为已读");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)view, L"视图(&V)");

    HMENU article = CreatePopupMenu();
    AppendMenuW(article, MF_STRING, IDM_OPEN, L"打开原文(&O)\tEnter");
    AppendMenuW(article, MF_STRING, IDM_MARK_READ, L"切换已读(&M)\tSpace");
    AppendMenuW(article, MF_STRING, IDM_BOOKMARK, L"切换收藏(&B)\tCtrl+B");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)article, L"文章(&R)");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_CHECK_UPDATE, L"检查更新(&U)");
    AppendMenuW(help, MF_SEPARATOR, 0, NULL);
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"关于(&A)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)help, L"帮助(&H)");
    return menu;
}

static void layout(gui_t *gui, HWND hwnd)
{
    RECT rect;
    GetClientRect(hwnd, &rect);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    int status_height = 26;
    int content_top = HEADER_HEIGHT + TOOLBAR_HEIGHT;
    int list_width = (int)(width * 0.44);

    /* 第二行：左侧视图切换，右侧搜索框 */
    int seg_width = 68;
    int seg_height = 30;
    int seg_gap = 6;
    MoveWindow(gui->btn_all, PAD, HEADER_HEIGHT + 11, seg_width, seg_height, TRUE);
    MoveWindow(gui->btn_unread, PAD + seg_width + seg_gap, HEADER_HEIGHT + 11, seg_width,
               seg_height, TRUE);
    MoveWindow(gui->btn_starred, PAD + (seg_width + seg_gap) * 2, HEADER_HEIGHT + 11, seg_width,
               seg_height, TRUE);
    MoveWindow(gui->search, list_width - 300 - PAD, HEADER_HEIGHT + 12, 300, 28, TRUE);
    MoveWindow(gui->list, 0, content_top, list_width, height - content_top - status_height, TRUE);
    MoveWindow(gui->detail, list_width + 1, content_top, width - list_width - 1,
               height - content_top - status_height, TRUE);

    /* 顶部按钮靠右排列 */
    int button_width = 96;
    int button_height = 32;
    int gap = 10;
    int right = width - PAD;
    MoveWindow(gui->btn_update, right - button_width, 26, button_width, button_height, TRUE);
    right -= button_width + gap;
    MoveWindow(gui->btn_add, right - button_width, 26, button_width, button_height, TRUE);
    right -= button_width + gap;
    MoveWindow(gui->btn_refresh, right - button_width, 26, button_width, button_height, TRUE);
}

/* -------------------------------------------------------------------------- */
/* 主窗口                                                                     */
/* -------------------------------------------------------------------------- */
static void paint_header(gui_t *gui, HDC dc, int width)
{
    RECT header = {0, 0, width, HEADER_HEIGHT + TOOLBAR_HEIGHT};
    HBRUSH background = CreateSolidBrush(COLOR_CARD);
    FillRect(dc, &header, background);
    DeleteObject(background);

    HPEN border = CreatePen(PS_SOLID, 1, COLOR_BORDER);
    HGDIOBJ old_pen = SelectObject(dc, border);
    MoveToEx(dc, 0, HEADER_HEIGHT + TOOLBAR_HEIGHT - 1, NULL);
    LineTo(dc, width, HEADER_HEIGHT + TOOLBAR_HEIGHT - 1);
    SelectObject(dc, old_pen);
    DeleteObject(border);

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, gui->font_title);
    SetTextColor(dc, COLOR_TEXT);
    RECT title = {PAD, 10, width / 2, 46};
    DrawTextW(dc, L"RSS Aggregator", -1, &title, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dc, gui->font_sub);
    SetTextColor(dc, COLOR_MUTED);
    wchar_t subtitle[256];
    swprintf(subtitle, 256, L"本地阅读器 · %hs · 未读 %ld", rssagg_version(),
             store_count_unread(&gui->store));
    RECT sub = {PAD, 46, width / 2, 68};
    DrawTextW(dc, subtitle, -1, &sub, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
}

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    switch (msg) {
    case WM_CREATE: {
        g_gui.main = hwnd;
        g_gui.hover_row = -1;

        g_gui.search = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0,
                                       10, 10, hwnd, (HMENU)ID_SEARCH, NULL, NULL);

        g_gui.btn_refresh = CreateWindowExW(0, L"BUTTON", L"刷新", WS_CHILD | WS_VISIBLE |
                                                BS_OWNERDRAW | WS_TABSTOP,
                                            0, 0, 10, 10, hwnd, (HMENU)ID_BTN_REFRESH, NULL, NULL);
        g_gui.btn_add = CreateWindowExW(0, L"BUTTON", L"添加源", WS_CHILD | WS_VISIBLE |
                                            BS_OWNERDRAW | WS_TABSTOP,
                                        0, 0, 10, 10, hwnd, (HMENU)ID_BTN_ADD, NULL, NULL);
        g_gui.btn_update = CreateWindowExW(0, L"BUTTON", L"检查更新", WS_CHILD | WS_VISIBLE |
                                               BS_OWNERDRAW | WS_TABSTOP,
                                           0, 0, 10, 10, hwnd, (HMENU)ID_BTN_UPDATE, NULL, NULL);

        g_gui.btn_all = CreateWindowExW(0, L"BUTTON", L"全部", WS_CHILD | WS_VISIBLE |
                                            BS_OWNERDRAW | WS_TABSTOP,
                                        0, 0, 10, 10, hwnd, (HMENU)ID_BTN_ALL, NULL, NULL);
        g_gui.btn_unread = CreateWindowExW(0, L"BUTTON", L"未读", WS_CHILD | WS_VISIBLE |
                                               BS_OWNERDRAW | WS_TABSTOP,
                                           0, 0, 10, 10, hwnd, (HMENU)ID_BTN_UNREAD, NULL, NULL);
        g_gui.btn_starred = CreateWindowExW(0, L"BUTTON", L"收藏", WS_CHILD | WS_VISIBLE |
                                                BS_OWNERDRAW | WS_TABSTOP,
                                            0, 0, 10, 10, hwnd, (HMENU)ID_BTN_STARRED, NULL, NULL);

        g_gui.list = CreateWindowExW(0, L"RssAggList", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                     0, 0, 10, 10, hwnd, (HMENU)ID_LIST, NULL, NULL);
        g_gui.detail = CreateWindowExW(0, L"RssAggDetail", L"", WS_CHILD | WS_VISIBLE,
                                       0, 0, 10, 10, hwnd, (HMENU)ID_DETAIL, NULL, NULL);

        g_gui.font_title = CreateFontW(-30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_sub = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_row = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_row_bold = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_meta = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_body = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH, L"Segoe UI");
        g_gui.font_btn = CreateFontW(-14, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH, L"Segoe UI");

        SendMessageW(g_gui.search, WM_SETFONT, (WPARAM)g_gui.font_row, TRUE);
        SendMessageW(g_gui.search, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索标题或摘要…");

        refresh_all(&g_gui);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        layout(&g_gui, hwnd);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HBRUSH background = CreateSolidBrush(COLOR_BG);
        FillRect(dc, &client, background);
        DeleteObject(background);
        paint_header(&g_gui, dc, client.right);

        /* 搜索框下方的细分隔线（列表与详情之间） */
        int list_width = (int)(client.right * 0.44);
        HPEN pen = CreatePen(PS_SOLID, 1, COLOR_BORDER);
        HGDIOBJ old = SelectObject(dc, pen);
        MoveToEx(dc, list_width, HEADER_HEIGHT + TOOLBAR_HEIGHT, NULL);
        LineTo(dc, list_width, client.bottom);
        SelectObject(dc, old);
        DeleteObject(pen);

        /* 底部状态栏 */
        RECT status = {0, client.bottom - 26, client.right, client.bottom};
        HBRUSH status_bg = CreateSolidBrush(COLOR_CARD);
        FillRect(dc, &status, status_bg);
        DeleteObject(status_bg);
        HPEN status_pen = CreatePen(PS_SOLID, 1, COLOR_BORDER);
        old = SelectObject(dc, status_pen);
        MoveToEx(dc, 0, client.bottom - 26, NULL);
        LineTo(dc, client.right, client.bottom - 26);
        SelectObject(dc, old);
        DeleteObject(status_pen);

        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, g_gui.font_meta);
        SetTextColor(dc, COLOR_MUTED);
        RECT status_text = {PAD, client.bottom - 24, client.right - PAD, client.bottom - 4};
        DrawTextW(dc, g_gui.status_text, -1, &status_text,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lparam;
        if (item->CtlType == ODT_BUTTON) {
            SendMessageW(item->hwndItem, WM_PAINT, 0, 0);
            return TRUE;
        }
        return FALSE;
    }
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_BTN_REFRESH:
        case IDM_REFRESH: start_fetch(hwnd); return 0;
        case ID_BTN_ADD:
        case IDM_ADD_FEED: do_add_feed(hwnd); return 0;
        case ID_BTN_UPDATE:
        case IDM_CHECK_UPDATE: start_update_check(hwnd); return 0;
        case ID_BTN_ALL:
        case IDM_VIEW_ALL: g_gui.filter = 0; refresh_all(&g_gui); return 0;
        case ID_BTN_UNREAD:
        case IDM_VIEW_UNREAD: g_gui.filter = 1; refresh_all(&g_gui); return 0;
        case ID_BTN_STARRED:
        case IDM_VIEW_STARRED: g_gui.filter = 2; refresh_all(&g_gui); return 0;
        case IDM_EXIT: DestroyWindow(hwnd); return 0;
        case IDM_MARK_READ: do_toggle_read(); return 0;
        case IDM_BOOKMARK: do_toggle_bookmark(); return 0;
        case IDM_OPEN: do_open_original(hwnd); return 0;
        case IDM_MARK_ALL_READ: store_mark_all_read(&g_gui.store, 1); refresh_all(&g_gui); return 0;
        case IDM_OPML_IMPORT: do_import_opml(hwnd); return 0;
        case IDM_OPML_EXPORT: do_export_opml(hwnd); return 0;
        case IDM_ABOUT: {
            wchar_t message[512];
            swprintf(message, 512,
                     L"RSS Aggregator %ls\n原生 C 实现 · 本地桌面版\n\n仓库: %hs",
                     L"2.2.1", update_repo_url());
            MessageBoxW(hwnd, message, L"关于", MB_ICONINFORMATION);
            return 0;
        }
        case ID_SEARCH:
            if (HIWORD(wparam) == EN_CHANGE) {
                refresh_all(&g_gui);
            }
            return 0;
        }
        return 0;
    case WM_APP_FETCH_DONE: {
        g_fetching = 0;
        refresh_all(&g_gui);
        wchar_t message[128];
        swprintf(message, 128, L"刷新完成，新增 %d 篇", (int)wparam);
        swprintf(g_gui.status_text, 256, L"%ls", message);
        InvalidateRect(g_gui.status, NULL, TRUE);
        return 0;
    }
    case WM_APP_UPDATE_DONE: {
        update_info_t *info = (update_info_t *)wparam;
        if (info != NULL) {
            if (info->has_update) {
                wchar_t message[1024];
                swprintf(message, 1024, L"%hs\n\n是否打开下载页面？", info->message);
                if (MessageBoxW(hwnd, message, L"发现新版本", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                    wchar_t url[512];
                    to_wide(info->url, url, 512);
                    ShellExecuteW(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);
                }
            } else {
                wchar_t message[1024];
                swprintf(message, 1024, L"%hs\n\n仓库: %hs", info->message, update_repo_url());
                MessageBoxW(hwnd, message, L"检查更新", MB_ICONINFORMATION);
            }
            free(info);
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wparam;
        SetTextColor(dc, COLOR_MUTED);
        SetBkColor(dc, COLOR_BG);
        return (LRESULT)GetStockObject(NULL_BRUSH);
    }
    case WM_TIMER:
        if (wparam == 1) {
            KillTimer(hwnd, 1);
            if (g_screenshot_requested) {
                int ok = save_window_bmp(hwnd, g_screenshot_path);
                printf("screenshot %s\n", ok ? "ok" : "failed");
                fflush(stdout);
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (wparam == VK_F5) {
            start_fetch(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

/* -------------------------------------------------------------------------- */
/* 截图                                                                       */
/* -------------------------------------------------------------------------- */
static int save_window_bmp(HWND hwnd, const wchar_t *path)
{
    RECT rect;
    if (!GetWindowRect(hwnd, &rect)) {
        return 0;
    }
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return 0;
    }

    HDC window_dc = GetWindowDC(hwnd);
    HDC memory_dc = CreateCompatibleDC(window_dc);
    HBITMAP bitmap = CreateCompatibleBitmap(window_dc, width, height);
    HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    PrintWindow(hwnd, memory_dc, PW_RENDERFULLCONTENT);

    BITMAPINFOHEADER header;
    memset(&header, 0, sizeof(header));
    header.biSize = sizeof(header);
    header.biWidth = width;
    header.biHeight = height;
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biCompression = BI_RGB;

    int stride = ((width * 3 + 3) / 4) * 4;
    DWORD pixel_size = (DWORD)(stride * height);
    unsigned char *pixels = (unsigned char *)xcalloc(pixel_size, 1);
    int ok = GetDIBits(memory_dc, bitmap, 0, (UINT)height, pixels, (BITMAPINFO *)&header,
                       DIB_RGB_COLORS);

    BITMAPFILEHEADER file_header;
    memset(&file_header, 0, sizeof(file_header));
    file_header.bfType = 0x4D42;
    file_header.bfOffBits = sizeof(file_header) + sizeof(header);
    file_header.bfSize = file_header.bfOffBits + pixel_size;

    FILE *fh = _wfopen(path, L"wb");
    if (fh != NULL && ok) {
        fwrite(&file_header, sizeof(file_header), 1, fh);
        fwrite(&header, sizeof(header), 1, fh);
        fwrite(pixels, 1, pixel_size, fh);
        fclose(fh);
    } else {
        if (fh) {
            fclose(fh);
        }
        ok = 0;
    }

    free(pixels);
    SelectObject(memory_dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    ReleaseDC(hwnd, window_dc);
    return ok;
}

/* -------------------------------------------------------------------------- */
/* 入口                                                                       */
/* -------------------------------------------------------------------------- */
int main(int argc, char **argv)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    int show = SW_SHOW;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            MultiByteToWideChar(CP_UTF8, 0, argv[++i], -1, g_screenshot_path, 260);
            g_screenshot_requested = 1;
        }
    }

    HWND console = GetConsoleWindow();
    if (console != NULL) {
        ShowWindow(console, SW_HIDE);
    }

    log_init("rssagg-gui.log", LOG_WARN);

    if (!config_load(&g_gui.cfg, "config.yaml")) {
        MessageBoxW(NULL, L"找不到 config.yaml，请把它放在程序同目录。", L"RSS Aggregator",
                    MB_ICONERROR);
        return 1;
    }
    snprintf(g_gui.data_dir, sizeof(g_gui.data_dir), "%s",
             config_get(&g_gui.cfg, "database.data_dir", "data"));
    store_init(&g_gui.store, g_gui.data_dir);
    ensure_dir(g_gui.data_dir);
    store_load(&g_gui.store);

    WNDCLASSW list_class;
    memset(&list_class, 0, sizeof(list_class));
    list_class.lpfnWndProc = list_proc;
    list_class.hInstance = instance;
    list_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    list_class.lpszClassName = L"RssAggList";
    RegisterClassW(&list_class);

    WNDCLASSW detail_class;
    memset(&detail_class, 0, sizeof(detail_class));
    detail_class.lpfnWndProc = detail_proc;
    detail_class.hInstance = instance;
    detail_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    detail_class.lpszClassName = L"RssAggDetail";
    RegisterClassW(&detail_class);

    WNDCLASSW button_class;
    memset(&button_class, 0, sizeof(button_class));
    button_class.lpfnWndProc = button_proc;
    button_class.hInstance = instance;
    button_class.hCursor = LoadCursor(NULL, IDC_HAND);
    button_class.lpszClassName = L"RssAggButton";
    RegisterClassW(&button_class);
    /* 让自绘按钮使用我们自己的窗口类：用 SetWindowLongPtr 替换过程不现实，
       这里通过子类化实现 */
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = main_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"RssAggMain";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, L"RssAggMain", L"RSS Aggregator",
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                                CW_USEDEFAULT, 1180, 780, NULL, build_menu(), instance, NULL);
    if (hwnd == NULL) {
        MessageBoxW(NULL, L"窗口创建失败。", L"RSS Aggregator", MB_ICONERROR);
        return 1;
    }

    /* 按钮改成自绘类 */
    SetWindowLongPtrW(g_gui.btn_refresh, GWLP_WNDPROC, (LONG_PTR)button_proc);
    SetWindowLongPtrW(g_gui.btn_add, GWLP_WNDPROC, (LONG_PTR)button_proc);
    SetWindowLongPtrW(g_gui.btn_update, GWLP_WNDPROC, (LONG_PTR)button_proc);
    SetWindowLongPtrW(g_gui.btn_all, GWLP_WNDPROC, (LONG_PTR)button_proc);
    SetWindowLongPtrW(g_gui.btn_unread, GWLP_WNDPROC, (LONG_PTR)button_proc);
    SetWindowLongPtrW(g_gui.btn_starred, GWLP_WNDPROC, (LONG_PTR)button_proc);

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    layout(&g_gui, hwnd);
    refresh_all(&g_gui);
    if (g_gui.visible_count > 0) {
        select_article(&g_gui, g_gui.visible[0]->id);
    }
    start_fetch(hwnd);

    if (g_screenshot_requested) {
        SetTimer(hwnd, 1, 1800, NULL);
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    free(g_gui.visible);
    store_free(&g_gui.store);
    config_free(&g_gui.cfg);
    log_close();
    return 0;
}
