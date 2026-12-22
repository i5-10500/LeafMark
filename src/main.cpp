#define _UNICODE
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <memory>
#include "Scintilla.h"
#include "markdown.h"

constexpr auto ClassName = L"LeafMark.Main.1";
COLORREF paper, ink, gray, mint, teal, border, pale, hover, red;
enum ThemeMode { Light, Dark, System };
DWORD theme = System;
bool dark = false;
HBRUSH surface = nullptr;
constexpr auto prefs = L"Software\\LeafMark";
HINSTANCE instance;
HWND win, preview, issues, findBox;
HFONT ui, small, symbol, heavy;
int dpi = 96, W, H, bottom, active = -1, untitled, firstTab, hot;
bool panel = false, searching = false, wrap = true, loading = false;
int px(int x) {
    return MulDiv(x, dpi, 96);
}
int dip(int x) {
    return MulDiv(x, 96, dpi);
}
LRESULT sci(HWND h, UINT m, WPARAM w = 0, LPARAM l = 0) {
    return SendMessage(h, m, w, l);
}
struct Tab {
    HWND edit;
    wstring path, title;
    bool bom = false, read = false;
    unsigned version = 0;
    vector<Issue> warnings;
    int sourceTop = 0;
    int readTop = -1;
    bool dirty() const { return sci(edit, SCI_GETMODIFY); }
};
vector<Tab> tabs;
Tab &doc() {
    return tabs[active];
}
HWND view() {
    return doc().read ? preview : doc().edit;
}
wstring nameOf(wstring path) {
    return path.substr(path.find_last_of(L"\\/") + 1);
}
void redraw() {
    InvalidateRect(win, nullptr, FALSE);
}
void caption() {
    auto &t = doc();
    SetWindowText(win, ((t.dirty() ? L"● " : wstring()) + t.title + L"  –  LeafMark").c_str());
    redraw();
}
int prompt(wstring text, bool confirm);
bool allowReplace(const wstring &path);
void error(const wchar_t *msg) {
    prompt(msg, false);
}
#include "preview.h"
DWORD setting(const wchar_t *path, const wchar_t *key, DWORD fallback) {
    DWORD value = 0, n = sizeof(value);
    return RegGetValue(HKEY_CURRENT_USER, path, key, RRF_RT_REG_DWORD, nullptr, &value, &n) == ERROR_SUCCESS
               ? value
               : fallback;
}
void recolor(HWND h, bool read) {
    auto set = [h](int m, WPARAM w, LPARAM l = 0) { sci(h, m, w, l); };
    SetWindowTheme(h, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    for (int i = 0; i <= Page::Header; i++) {
        set(SCI_STYLESETBACK, i, paper);
        set(SCI_STYLESETFORE, i, ink);
    }
    set(SCI_STYLESETBACK, STYLE_DEFAULT, paper);
    set(SCI_STYLESETFORE, STYLE_DEFAULT, ink);
    set(SCI_SETSELBACK, true, dark ? RGB(81, 57, 123) : RGB(188, 231, 223));
    set(SCI_SETCARETFORE, teal);
    set(SCI_STYLESETBACK, STYLE_LINENUMBER, paper);
    set(SCI_STYLESETFORE, STYLE_LINENUMBER, dark ? RGB(153, 143, 177) : RGB(140, 155, 163));
    set(SCI_SETCARETLINEBACK, dark ? RGB(37, 31, 52) : RGB(244, 250, 249));
    if (read) {
        for (int i : {4, 7, 9})
            set(SCI_STYLESETFORE, i, teal);
        set(SCI_STYLESETFORE, Page::Quote, gray);
        set(SCI_STYLESETFORE, Page::Muted, dark ? RGB(158, 146, 184) : RGB(126, 140, 144));
        set(SCI_STYLESETBACK, Page::Code, codePaper());
        set(SCI_STYLESETFORE, Page::Code, codeInk());
        set(SCI_STYLESETFORE, Page::Inline, codeInk());
        set(SCI_STYLESETBACK, Page::Header, mint);
        set(SCI_STYLESETFORE, Page::Header, teal);
    }
    InvalidateRect(h, nullptr, TRUE);
}
void applyTheme() {
    dark = theme == Dark || (theme == System &&
                             !setting(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                                      L"AppsUseLightTheme", 1));
    paper = dark ? RGB(22, 19, 31) : RGB(255, 255, 255);
    ink = dark ? RGB(241, 236, 252) : RGB(31, 44, 51);
    gray = dark ? RGB(187, 178, 208) : RGB(89, 105, 114);
    mint = dark ? RGB(37, 29, 54) : RGB(227, 239, 237);
    teal = dark ? RGB(190, 158, 255) : RGB(0, 113, 102);
    border = dark ? RGB(64, 53, 85) : RGB(222, 230, 231);
    pale = dark ? RGB(31, 26, 44) : RGB(245, 248, 249);
    hover = dark ? RGB(57, 46, 79) : RGB(218, 231, 230);
    red = dark ? RGB(255, 159, 175) : RGB(185, 61, 42);
    if (surface)
        DeleteObject(surface);
    surface = CreateSolidBrush(paper);
    BOOL flag = dark;
    DwmSetWindowAttribute(win, 20, &flag, sizeof(flag));
    DwmSetWindowAttribute(win, 35, &mint, sizeof(mint));
    DwmSetWindowAttribute(win, 36, &ink, sizeof(ink));
    if (preview)
        recolor(preview, true);
    for (auto &tab : tabs)
        recolor(tab.edit, false);
    if (issues)
        SetWindowTheme(issues, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    RedrawWindow(win, 0, 0, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}
void fonts() {
    for (auto f : {ui, small, symbol, heavy})
        if (f)
            DeleteObject(f);
    auto create = [](int n, int weight, const wchar_t *font = L"Microsoft YaHei UI") {
        return CreateFont(-n, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, font);
    };
    ui = create(14, 400);
    small = create(12, 400);
    heavy = create(14, 600);
    symbol = create(16, 400, L"Segoe MDL2 Assets");
    static HFONT control;
    if (control)
        DeleteObject(control);
    control = create(px(14), 400);
    for (auto h : {issues, findBox})
        SendMessage(h, WM_SETFONT, (WPARAM)control, TRUE);
}
HWND editor(bool read) {
    HWND h = CreateWindow(L"Scintilla", L"", WS_CHILD | WS_VSCROLL | WS_HSCROLL, 0, 0, 0, 0, win, 0,
                          instance, 0);
    auto set = [h](int m, WPARAM w = 0, LPARAM l = 0) { sci(h, m, w, l); };
    set(SCI_SETCODEPAGE, SC_CP_UTF8);
    set(SCI_USEPOPUP, 0);
    set(SCI_SETTECHNOLOGY, read ? SC_TECHNOLOGY_DIRECTWRITEDC : SC_TECHNOLOGY_DIRECTWRITE);
    set(SCI_SETMODEVENTMASK, read ? 0 : SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);
    set(SCI_STYLESETFONT, STYLE_DEFAULT, (LPARAM)(read ? "Microsoft YaHei UI" : "Consolas"));
    set(SCI_STYLESETSIZE, STYLE_DEFAULT, 12);
    set(SCI_STYLESETFORE, STYLE_DEFAULT, ink);
    set(SCI_STYLECLEARALL);
    set(SCI_SETEXTRAASCENT, px(read ? 4 : 3));
    set(SCI_SETEXTRADESCENT, px(3));
    set(SCI_SETMARGINWIDTHN, 1, 0);
    set(SCI_SETMARGINLEFT, 0, px(16));
    set(SCI_SETMARGINRIGHT, 0, px(16));
    set(SCI_SETCARETWIDTH, 2);
    set(SCI_SETENDATLASTLINE, true);
    set(SCI_SETTABWIDTH, 4);
    set(SCI_SETSCROLLWIDTH, 1);
    set(SCI_SETSCROLLWIDTHTRACKING, true);
    if (read) {
        set(SCI_SETCARETSTYLE, CARETSTYLE_INVISIBLE);
        static_assert(Page::Inline == 12, "Keep in sync with preview-wrap.inc");
        set(SCI_SETWRAPMODE, SC_WRAP_WHITESPACE);
        set(SCI_SETUNDOCOLLECTION, false);
        for (int i : {1, 3, 8, 9, 10})
            set(SCI_STYLESETBOLD, i, true);
        for (int i : {2, 3, 6})
            set(SCI_STYLESETITALIC, i, true);
        set(SCI_STYLESETUNDERLINE, Page::Link, true);
        set(SCI_STYLESETFONT, Page::Code, (LPARAM) "Consolas");
        set(SCI_STYLESETFONT, Page::Inline, (LPARAM) "Consolas");
        set(SCI_STYLESETEOLFILLED, Page::Code, true);
        set(SCI_STYLESETEOLFILLED, Page::Header, true);
        set(SCI_STYLESETBOLD, Page::Header, true);
        set(SCI_STYLESETSIZE, 8, 19);
        set(SCI_STYLESETSIZE, 9, 16);
        set(SCI_STYLESETSIZE, 10, 14);
        set(SCI_SETREADONLY, true);
    } else {
        set(SCI_SETEOLMODE, SC_EOL_LF);
        set(SCI_SETMARGINWIDTHN, 0, px(56));
        set(SCI_STYLESETSIZE, STYLE_LINENUMBER, 10);
        set(SCI_SETCARETLINEVISIBLE, true);
        set(SCI_SETWRAPMODE, wrap ? SC_WRAP_WORD : SC_WRAP_NONE);
    }
    recolor(h, read);
    return h;
}
void layout() {
    if (active < 0)
        return;
    RECT r;
    GetClientRect(win, &r);
    W = dip(r.right);
    H = dip(r.bottom);
    bottom = H - 30 - (panel ? min(196, H / 3) : 0);
    int top = 100 + (searching ? 46 : 0);
    MoveWindow(doc().edit, 0, px(top), r.right, px(bottom - top - 10), TRUE);
    int pad = px(clamp(W / 40, 12, 48));
    MoveWindow(preview, pad, px(top), r.right - 2 * pad, px(bottom - top - 10), TRUE);
    MoveWindow(issues, px(18), px(bottom + 41), r.right - px(36), px(H - bottom - 77), TRUE);
    ShowWindow(issues, panel && !doc().warnings.empty() ? SW_SHOWNA : SW_HIDE);
    MoveWindow(findBox, px(W - 389), px(98), px(260), px(28), TRUE);
    ShowWindow(findBox, searching ? SW_SHOWNA : SW_HIDE);
    redraw();
}
void listIssues() {
    SendMessage(issues, WM_SETREDRAW, FALSE, 0);
    SendMessage(issues, LB_RESETCONTENT, 0, 0);
    for (auto &i : doc().warnings) {
        auto s = L"  第 " + to_wstring(i.line) + L" 行      " + i.message;
        SendMessage(issues, LB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
    SendMessage(issues, WM_SETREDRAW, TRUE, 0);
    layout();
}
string source(HWND h) {
    size_t n = sci(h, SCI_GETLENGTH);
    string s(n + 1, 0);
    sci(h, SCI_GETTEXT, n + 1, (LPARAM)s.data());
    s.resize(n);
    return s;
}

// Keep only the newest pending snapshot and discard results from superseded edits.
struct Job {
    wstring path;
    unsigned id;
    bool render;
    string data;
    vector<Issue> warnings;
    Page page;
};
mutex lockJobs;
condition_variable wake;
unique_ptr<Job> pending, done;
bool stopping = false, busy = false;
unsigned serial = 0;
HWND cached = nullptr;
unsigned cachedVersion = 0;
void worker() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    unique_lock<mutex> guard(lockJobs);
    for (;;) {
        wake.wait(guard, [] { return stopping || pending; });
        if (stopping) {
            guard.unlock();
            if (SUCCEEDED(com))
                CoUninitialize();
            return;
        }
        auto j = move(pending);
        guard.unlock();
        vector<Repair> repairs;
        j->warnings = check(j->data, &repairs);
        if (j->render && !buildPage(j->page, j->data, repairs, j->path))
            j->warnings.push_back({1, L"部分内容解析失败，已保留原文"});
        guard.lock();
        done = move(j);
        PostMessage(win, WM_APP, 0, 0);
    }
}
void queueCheck(int delay) {
    ++serial;
    busy = true;
    SetTimer(win, 1, delay, nullptr);
    redraw();
}
void submit() {
    KillTimer(win, 1);
    auto j = make_unique<Job>();
    j->id = serial;
    j->render = doc().read;
    j->path = doc().path;
    j->page.lineHeight = max(1, int(sci(preview, SCI_TEXTHEIGHT)));
    j->page.width = tableWidth();
    j->page.em = tableEm();
    if (j->render) {
        // Measure several monospace glyphs together to retain fractional advances.
        constexpr char sample[] = "00000000000000000000000000000000";
        j->page.inlineAdvance =
            (sci(preview, SCI_TEXTWIDTH, Page::Inline, (LPARAM)sample) + 1.0) / (sizeof(sample) - 1);
    }
    j->data = source(doc().edit);
    lock_guard<mutex> guard(lockJobs);
    pending = move(j);
    wake.notify_one();
}
void acceptJob() {
    unique_ptr<Job> j;
    {
        lock_guard<mutex> guard(lockJobs);
        j = move(done);
    }
    if (!j || serial != j->id)
        return;
    busy = false;
    doc().warnings = move(j->warnings);
    if (j->render && doc().read) {
        auto &p = j->page;
        if (IsWindowVisible(preview))
            doc().sourceTop = mappedTop(preview);
        if ((!p.rows.empty() || !p.images.empty()) && (p.width != tableWidth() || p.em != tableEm())) {
            queueCheck(100);
            return;
        }
        SendMessage(preview, WM_SETREDRAW, FALSE, 0);
        sci(preview, SCI_SETREADONLY, false);
        sci(preview, SCI_CLEARALL);
        sci(preview, SCI_ADDTEXT, p.text.size(), (LPARAM)p.text.data());
        sci(preview, SCI_STARTSTYLING, 0);
        sci(preview, SCI_SETSTYLINGEX, p.styles.size(), (LPARAM)p.styles.data());
        sci(preview, SCI_GOTOPOS, 0);
        decorate(p);
        sci(preview, SCI_SETREADONLY, true);
        cached = doc().edit;
        cachedVersion = doc().version;
        SendMessage(preview, WM_SETREDRAW, TRUE, 0);
        ShowWindow(preview, SW_SHOW);
        restoreTop(preview, mappedPosition(doc().edit, doc().sourceTop));
        doc().readTop = topPosition(preview);
        InvalidateRect(preview, 0, FALSE);
        if (!searching && GetActiveWindow() == win)
            SetFocus(preview);
    }
    listIssues();
}
void selectTab(int index) {
    if (active >= 0 && doc().read && IsWindowVisible(preview) && doc().readTop != topPosition(preview))
        doc().sourceTop = mappedTop(preview);
    if (active >= 0)
        ShowWindow(doc().edit, SW_HIDE);
    ShowWindow(preview, SW_HIDE);
    active = index;
    auto &t = doc();
    bool reuse =
        t.read && cached == t.edit && cachedVersion == t.version && !deco.hasImages && !layoutStale();
    ++serial;
    busy = false;
    KillTimer(win, 1);
    if (!reuse)
        queueCheck(15);
    listIssues();
    if (!t.read || reuse)
        ShowWindow(view(), SW_SHOW);
    if (reuse) {
        restoreTop(preview, mappedPosition(t.edit, t.sourceTop));
        t.readTop = topPosition(preview);
    }
    SetFocus(searching ? findBox : view());
    caption();
}
void newTab(wstring path = {}, string data = {}, bool bom = false) {
    loading = true;
    HWND h = editor(false);
    sci(h, SCI_SETUNDOCOLLECTION, false);
    if (data.size() > 2 * 1024 * 1024)
        sci(h, SCI_SETWRAPMODE, SC_WRAP_NONE);
    auto pos = data.find_first_of("\r\n");
    if (pos != data.npos && data[pos] == '\r')
        sci(h, SCI_SETEOLMODE, data[pos + 1] == '\n' ? SC_EOL_CRLF : SC_EOL_CR);
    sci(h, SCI_ALLOCATE, data.size() + 1024);
    sci(h, SCI_ADDTEXT, data.size(), (LPARAM)data.data());
    sci(h, SCI_GOTOPOS, 0);
    sci(h, SCI_SETUNDOCOLLECTION, true);
    sci(h, SCI_SETSAVEPOINT);
    loading = false;
    tabs.push_back({h, path, path.empty() ? L"无标题 " + to_wstring(++untitled) : nameOf(path), bom});
    selectTab(int(tabs.size()) - 1);
}

constexpr auto filters = L"Markdown 文档\0*.md;*.markdown;*.mdown\0文本文件\0*.txt\0所有文件\0*.*\0\0";
void closeTab(int i);
void openFile(wstring path) {
    wchar_t full[32768];
    auto len = GetFullPathName(path.c_str(), 32768, full, nullptr);
    if (!len || len >= 32768)
        return error(L"文件路径无效。");
    path = full;
    for (int i = 0; i < int(tabs.size()); i++)
        if (!_wcsicmp(path.c_str(), tabs[i].path.c_str()))
            return selectTab(i);
    HANDLE file = CreateFile(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return error((L"无法打开文件\n" + path).c_str());
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart > 128LL * 1024 * 1024) {
        CloseHandle(file);
        return error(L"单个文件最大支持 128 MiB。");
    }
    string data(size.LowPart, 0);
    DWORD n;
    bool ok = ReadFile(file, data.data(), data.size(), &n, nullptr) && n == data.size();
    CloseHandle(file);
    if (!ok)
        return error(L"读取失败。");
    bool bom = data.compare(0, 3, "\xef\xbb\xbf") == 0;
    if (bom)
        data.erase(0, 3);
    if (data.find('\0') != string::npos ||
        (!data.empty() &&
         !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), data.size(), nullptr, 0)))
        return error(L"请使用 UTF-8 文本文件。此文件含有无效编码或二进制数据。");
    bool replace =
        tabs.size() == 1 && doc().path.empty() && !doc().dirty() && !sci(doc().edit, SCI_GETLENGTH);
    newTab(path, move(data), bom);
    if (replace)
        closeTab(0);
}
void browse() {
    vector<wchar_t> buf(65536);
    OPENFILENAME o{sizeof(o)};
    o.hwndOwner = win;
    o.lpstrFilter = filters;
    o.lpstrFile = buf.data();
    o.nMaxFile = buf.size();
    o.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileName(&o))
        return;
    wstring dir = buf.data();
    auto p = buf.data() + dir.size() + 1;
    if (!*p)
        openFile(dir);
    else
        for (; *p; p += wcslen(p) + 1)
            openFile(dir + L"\\" + p);
}
bool save(bool as = false) {
    auto &t = doc();
    wstring path = t.path;
    bool replace = !path.empty();
    if (as || path.empty()) {
        wchar_t buf[32768] = {};
        if (!path.empty())
            wcscpy(buf, path.c_str());
        OPENFILENAME o{sizeof(o)};
        o.hwndOwner = win;
        o.lpstrFilter = filters;
        o.lpstrFile = buf;
        o.nMaxFile = 32768;
        o.lpstrDefExt = L"md";
        o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (!GetSaveFileName(&o))
            return false;
        path = buf;
        for (auto &other : tabs)
            if (&other != &t && !_wcsicmp(path.c_str(), other.path.c_str())) {
                error(L"该文件已在另一标签页打开。");
                return false;
            }
        replace = GetFileAttributes(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (replace && !allowReplace(path))
            return false;
    }
    string s = source(t.edit);
    if (t.bom)
        s.insert(0, "\xef\xbb\xbf");
    auto tmp = path + L".leaf-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount());
    HANDLE f = CreateFile(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    bool created = f != INVALID_HANDLE_VALUE;
    DWORD n = 0;
    bool ok = created && WriteFile(f, s.data(), s.size(), &n, 0) && n == s.size() && FlushFileBuffers(f);
    if (created)
        CloseHandle(f);
    if (!ok || !MoveFileEx(tmp.c_str(), path.c_str(),
                           (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH)) {
        if (created)
            DeleteFile(tmp.c_str());
        error(L"保存未完成，请检查写入权限和磁盘空间。");
        return false;
    }
    if (t.path != path) {
        ++t.version;
        if (t.read)
            queueCheck(15);
    }
    t.path = path;
    t.title = nameOf(path);
    sci(t.edit, SCI_SETSAVEPOINT);
    caption();
    return true;
}
bool confirm(int i) {
    if (!tabs[i].dirty())
        return true;
    selectTab(i);
    int choice = prompt(doc().title, true);
    return choice == IDNO || (choice == IDYES && save());
}
void closeTab(int i) {
    if (!confirm(i))
        return;
    HWND h = tabs[i].edit;
    if (cached == h)
        cached = nullptr;
    int next = active - (i < active);
    ShowWindow(doc().edit, SW_HIDE);
    active = -1;
    DestroyWindow(h);
    tabs.erase(tabs.begin() + i);
    if (tabs.empty())
        newTab();
    else
        selectTab(min(next, int(tabs.size()) - 1));
}

enum Cmd {
    New = 1,
    Open,
    Save,
    SaveAs,
    Close,
    File,
    Edit,
    View,
    AllTabs,
    Source,
    Read,
    Problems,
    Wrap,
    Find,
    Next,
    Prev,
    HideFind,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    SelectAll,
    Bold,
    Italic,
    Code,
    ZoomIn,
    ZoomOut,
    Reset,
    Quit,
    Theme,
    UseLight,
    UseDark,
    UseSystem,
    TabId = 10000,
    CloseId = 20000
};
#include "popup.h"
struct Hit {
    RECT r;
    int id;
};
vector<Hit> hits;
int hit(POINT pt) {
    pt = {dip(pt.x), dip(pt.y)};
    for (auto i = hits.rbegin(); i != hits.rend(); ++i)
        if (PtInRect(&i->r, pt))
            return i->id;
    return 0;
}
void paint() {
    PAINTSTRUCT ps;
    HDC target = BeginPaint(win, &ps);
    auto dc = CreateCompatibleDC(target);
    auto bmp = CreateCompatibleBitmap(target, px(W) + 2, ps.rcPaint.bottom - ps.rcPaint.top);
    auto old = SelectObject(dc, bmp);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 96, 96, 0);
    SetViewportExtEx(dc, dpi, dpi, 0);
    SetViewportOrgEx(dc, 0, -ps.rcPaint.top, 0);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, GetStockObject(NULL_PEN));
    auto box = [&](int x, int y, int w, int h, COLORREF c, int radius = 0) {
        auto b = CreateSolidBrush(c);
        auto prev = SelectObject(dc, b);
        RoundRect(dc, x, y, x + w + 1, y + h + 1, radius * 2, radius * 2);
        SelectObject(dc, prev);
        DeleteObject(b);
    };
    auto label = [&](int x, int y, int w, int h, wstring s, HFONT f, COLORREF color, bool left = false) {
        RECT r{x, y, x + w, y + h};
        SelectObject(dc, f);
        SetTextColor(dc, color);
        DrawText(dc, s.c_str(), -1, &r,
                 DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (left ? DT_LEFT : DT_CENTER));
    };
    auto button = [&](int id, int x, int y, int w, int h, wstring s, HFONT f, COLORREF c,
                      bool selected = false) {
        hits.push_back({{x, y, x + w, y + h}, id});
        if (selected || id == hot)
            box(x, y, w, h, selected ? teal : hover, 6);
        label(x, y, w, h, s, f, selected ? paper : c);
    };
    hits.clear();
    box(0, 0, W + 2, H + 2, paper);
    box(0, 0, W, 44, mint);
    int count = tabs.size(), show = min(count, max(1, (W - 104) / 134));
    firstTab = clamp(firstTab, max(0, active - show + 1), min(active, count - show));
    int tw = min(221, (W - 104) / show), x = 10;
    for (int i = firstTab; i < firstTab + show; i++, x += tw) {
        bool on = i == active;
        hits.push_back({{x, 6, x + tw - 2, 44}, TabId + i});
        if (on || hot == TabId + i || hot == CloseId + i) {
            box(x, 6, tw - 2, 38, on ? paper : dark ? hover : RGB(239, 247, 245), 9);
            if (on)
                box(x, 33, tw - 2, 12, paper);
        } else
            box(x + tw - 2, 15, 1, 20, dark ? border : RGB(198, 215, 212));
        label(x + 9, 6, 25, 38, L"\uE8A5", symbol, teal);
        label(x + 39, 6, tw - 75, 38, tabs[i].title, ui, on ? ink : gray, true);
        bool dot = tabs[i].dirty() && hot != CloseId + i;
        button(CloseId + i, x + tw - 32, 12, 25, 25, dot ? L"●" : L"\uE711", dot ? small : symbol,
               dot ? teal : gray);
    }
    button(New, x + 4, 10, 33, 30, L"\uE710", symbol, ink);
    button(AllTabs, W - 46, 10, 34, 30, L"\uE70D", symbol, gray);
    button(File, 10, 51, 52, 31, L"文件", ui, ink);
    button(Edit, 63, 51, 52, 31, L"编辑", ui, ink);
    button(View, 116, 51, 52, 31, L"查看", ui, ink);
    box(180, 57, 1, 19, border);
    button(Open, 193, 51, 34, 31, L"\uE8E5", symbol, gray);
    button(Save, 230, 51, 34, 31, L"\uE74E", symbol, gray);
    button(Find, 267, 51, 34, 31, L"\uE721", symbol, gray);
    if (W >= 690) {
        box(314, 57, 1, 19, border);
        button(Bold, 327, 51, 34, 31, L"\uE8DD", symbol, gray);
        button(Italic, 364, 51, 34, 31, L"\uE8DB", symbol, gray);
        button(Code, 401, 51, 36, 31, L"</>", heavy, gray);
    }
    if (W >= 720 || W < 690)
        button(Theme, W - 250, 51, 35, 31, dark ? L"\uE708" : L"\uE706", symbol, gray);
    label(W - 210, 50, 42, 33, L"F6", small, gray);
    box(W - 166, 49, 152, 35, pale, 8);
    button(Source, W - 163, 52, 73, 29, L"源码", ui, ink, !doc().read);
    button(Read, W - 90, 52, 73, 29, L"阅读", ui, ink, doc().read);
    box(0, 89, W, 1, border);
    if (searching) {
        box(0, 90, W, 44, pale);
        box(W - 392, 96, 266, 32, paper, 5);
        box(W - 390, 126, 262, 2, teal);
        button(Prev, W - 119, 97, 32, 30, L"\uE70E", symbol, gray);
        button(Next, W - 84, 97, 32, 30, L"\uE70D", symbol, gray);
        button(HideFind, W - 47, 97, 32, 30, L"\uE711", symbol, gray);
    }
    auto n = doc().warnings.size();
    if (panel) {
        box(0, bottom, W, 1, border);
        label(18, bottom, 36, 38, L"问题", heavy, ink);
        box(19, bottom + 34, 32, 2, teal);
        label(60, bottom, 120, 38, L"Markdown", small, gray, true);
        button(Problems, W - 46, bottom + 4, 32, 30, L"\uE711", symbol, gray);
        if (!n)
            label(22, bottom + 43, W - 48, 32, busy ? L"正在检查…" : L"未发现格式问题", ui, gray, true);
    }
    if (doc().read && !IsWindowVisible(preview))
        label(0, 150, W, 45, L"正在生成阅读视图…", ui, gray);
    int y = H - 30;
    box(0, y, W, 30, pale);
    box(0, y, W, 1, border);
    button(Problems, 9, y + 2, 104, 26,
           busy ? L"检查中…" : (n ? L"⚠  问题  " : L"✓  问题  ") + to_wstring(n) + (n == 1000 ? L"+" : L""),
           small, n ? red : teal);
    auto h = view();
    int pos = sci(h, SCI_GETCURRENTPOS);
    label(127, y, 190, 30,
          L"行 " + to_wstring(1 + sci(h, SCI_LINEFROMPOSITION, pos)) + L"    列 " +
              to_wstring(1 + sci(h, SCI_GETCOLUMN, pos)),
          small, gray, true);
    if (W > 640)
        label(W - 352, y, 112, 30, L"Markdown", small, gray);
    label(W - 240, y, 68, 30, to_wstring((12 + sci(h, SCI_GETZOOM)) * 100 / 12) + L"%", small, gray);
    int eol = sci(doc().edit, SCI_GETEOLMODE);
    label(W - 170, y, 68, 30, eol == SC_EOL_LF ? L"LF" : eol == SC_EOL_CR ? L"CR" : L"CRLF", small, gray);
    label(W - 102, y, 94, 30, doc().bom ? L"UTF-8 BOM" : L"UTF-8", small, gray);
    SetMapMode(dc, MM_TEXT);
    SetViewportOrgEx(dc, 0, 0, 0);
    BitBlt(target, 0, ps.rcPaint.top, px(W) + 2, ps.rcPaint.bottom - ps.rcPaint.top, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(win, &ps);
}

void findNext(bool back) {
    wchar_t buf[1024];
    GetWindowText(findBox, buf, 1024);
    if (!*buf)
        return;
    char needle[4096];
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, needle, sizeof(needle), 0, 0);
    auto h = view();
    int len = sci(h, SCI_GETLENGTH);
    sci(h, SCI_SETSEARCHFLAGS, 0);
    for (int i = 0; i < 2; ++i) {
        sci(h, SCI_SETTARGETSTART,
            i ? (back ? len : 0) : sci(h, back ? SCI_GETSELECTIONSTART : SCI_GETSELECTIONEND));
        sci(h, SCI_SETTARGETEND, back ? 0 : len);
        if (sci(h, SCI_SEARCHINTARGET, strlen(needle), (LPARAM)needle) >= 0) {
            sci(h, SCI_SETSEL, sci(h, SCI_GETTARGETSTART), sci(h, SCI_GETTARGETEND));
            sci(h, SCI_SCROLLCARET);
            return;
        }
    }
    MessageBeep(MB_ICONINFORMATION);
}
void command(int c, POINT *context = nullptr) {
    HWND h = view();
    if (c >= CloseId)
        return closeTab(c - CloseId);
    if (c >= TabId)
        return selectTab(c - TabId);
    if (c == File || c == Edit || c == View || c == AllTabs || c == Theme) {
        Popup menu;
        auto item = [&](int id, wstring text, bool checked = false) { menu.add(id, move(text), checked); };
        if (c == Theme) {
            menu.width = 202;
            item(UseLight, L"浅色", theme == Light);
            item(UseDark, L"深色", theme == Dark);
            item(UseSystem, L"跟随系统", theme == System);
        } else if (c == File) {
            item(New, L"新建标签页\tCtrl+N");
            item(Open, L"打开…\tCtrl+O");
            item(Save, L"保存\tCtrl+S");
            item(SaveAs, L"另存为…\tCtrl+Shift+S");
            item(0, L"");
            item(Close, L"关闭标签页\tCtrl+W");
            item(Quit, L"退出\tAlt+F4");
        } else if (c == Edit) {
            item(Undo, L"撤销\tCtrl+Z");
            item(Redo, L"重做\tCtrl+Y");
            item(0, L"");
            item(Cut, L"剪切\tCtrl+X");
            item(Copy, L"复制\tCtrl+C");
            item(Paste, L"粘贴\tCtrl+V");
            item(SelectAll, L"全选\tCtrl+A");
            item(Find, L"查找\tCtrl+F");
            item(0, L"");
            item(Bold, L"粗体\tCtrl+B");
            item(Italic, L"斜体\tCtrl+I");
            item(Code, L"行内代码");
        } else if (c == View) {
            item(Source, L"源码", !doc().read);
            item(Read, L"阅读", doc().read);
            item(Problems, L"问题\tCtrl+Shift+M", panel);
            item(Wrap, L"源码自动换行", sci(doc().edit, SCI_GETWRAPMODE) != 0);
            item(Theme, L"主题\t›");
            item(0, L"");
            item(ZoomIn, L"放大\tCtrl++");
            item(ZoomOut, L"缩小\tCtrl+-");
            item(Reset, L"重置缩放\tCtrl+0");
        } else
            for (int i = 0; i < int(tabs.size()); i++)
                item(TabId + i, tabs[i].title, i == active);
        POINT at{px(c == File    ? 10
                    : c == Edit  ? 63
                    : c == View  ? 116
                    : c == Theme ? W - 250
                                 : W - 160),
                 px(c == AllTabs ? 43 : 86)};
        ClientToScreen(win, &at);
        int result = menu.show(context ? *context : at);
        if (result == Theme) {
            at.x += px(220);
            at.y += px(140);
            command(Theme, &at);
        } else if (result)
            command(result);
        return;
    }
    switch (c) {
    case UseLight:
    case UseDark:
    case UseSystem:
        theme = c - UseLight;
        RegSetKeyValue(HKEY_CURRENT_USER, prefs, L"Theme", REG_DWORD, &theme, sizeof(theme));
        applyTheme();
        break;
    case New:
        newTab();
        break;
    case Open:
        browse();
        break;
    case Save:
    case SaveAs:
        save(c == SaveAs);
        break;
    case Close:
        closeTab(active);
        break;
    case Quit:
        PostMessage(win, WM_CLOSE, 0, 0);
        break;
    case Read:
    case Source:
        if (doc().read != (c == Read)) {
            if (c == Read)
                doc().sourceTop = topPosition(doc().edit);
            else if (IsWindowVisible(preview) && doc().readTop != topPosition(preview))
                doc().sourceTop = mappedTop(preview);
            doc().read = c == Read;
            selectTab(active);
            if (c == Source) {
                auto ed = doc().edit;
                restoreTop(ed, doc().sourceTop);
                int caret = sci(ed, SCI_GETCURRENTPOS);
                RECT r;
                GetClientRect(ed, &r);
                auto y = sci(ed, SCI_POINTYFROMPOSITION, 0, caret);
                if ((y < 0 || y >= r.bottom) && sci(ed, SCI_GETSELECTIONEMPTY)) {
                    sci(ed, SCI_GOTOPOS, doc().sourceTop);
                    restoreTop(ed, doc().sourceTop);
                }
            }
        }
        break;
    case Problems:
        panel = !panel;
        layout();
        break;
    case Wrap:
        wrap = !sci(doc().edit, SCI_GETWRAPMODE);
        sci(doc().edit, SCI_SETWRAPMODE, wrap ? SC_WRAP_WORD : 0);
        break;
    case Find:
        searching = true;
        layout();
        SetFocus(findBox);
        SendMessage(findBox, EM_SETSEL, 0, -1);
        break;
    case HideFind:
        searching = false;
        layout();
        SetFocus(h);
        break;
    case Next:
    case Prev:
        findNext(c == Prev);
        break;
    case Undo:
        sci(h, SCI_UNDO);
        break;
    case Redo:
        sci(h, SCI_REDO);
        break;
    case Cut:
        sci(h, SCI_CUT);
        break;
    case Copy:
        sci(h, SCI_COPY);
        break;
    case Paste:
        sci(h, SCI_PASTE);
        break;
    case SelectAll:
        sci(h, SCI_SELECTALL);
        break;
    case ZoomIn:
    case ZoomOut:
    case Reset:
        sci(h, SCI_SETZOOM,
            c == Reset ? 0 : clamp(int(sci(h, SCI_GETZOOM)) + (c == ZoomIn ? 1 : -1), -5, 22));
        redraw();
        break;
    case Bold:
    case Italic:
    case Code: {
        if (doc().read)
            command(Source);
        h = doc().edit;
        string mark = c == Bold ? "**" : c == Italic ? "*" : "`";
        int start = sci(h, SCI_GETSELECTIONSTART), len = sci(h, SCI_GETSELECTIONEND) - start;
        string s(len + 1, 0);
        sci(h, SCI_GETSELTEXT, 0, (LPARAM)s.data());
        s.resize(len);
        s = mark + s + mark;
        sci(h, SCI_REPLACESEL, 0, (LPARAM)s.c_str());
        start += mark.size();
        sci(h, SCI_SETSEL, start, start + len);
        SetFocus(h);
        break;
    }
    }
}
int shortcut(int key) {
    bool shift = GetKeyState(VK_SHIFT) < 0;
    if (key == VK_F6)
        return doc().read ? Source : Read;
    if (key == VK_ESCAPE)
        return searching ? HideFind : panel ? Problems : 0;
    if (key == VK_F3 || (key == VK_RETURN && GetFocus() == findBox))
        return shift ? Prev : Next;
    if (GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0)
        return 0;
    switch (key) {
    case 'N':
    case 'T':
        return New;
    case 'O':
        return Open;
    case 'S':
        return shift ? SaveAs : Save;
    case 'W':
        return Close;
    case 'F':
        return Find;
    case 'M':
        return shift ? Problems : 0;
    case 'B':
        return Bold;
    case 'I':
        return Italic;
    case VK_OEM_PLUS:
    case VK_ADD:
        return ZoomIn;
    case VK_OEM_MINUS:
    case VK_SUBTRACT:
        return ZoomOut;
    case '0':
        return Reset;
    case VK_TAB:
        return TabId + (active + tabs.size() + (shift ? -1 : 1)) % tabs.size();
    }
    return 0;
}
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)l)->ptMinTrackSize = {px(570), px(430)};
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTINGCHANGE:
        if (theme == System && preview)
            applyTheme();
        break;
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w, ink);
        SetBkColor((HDC)w, paper);
        return (LRESULT)surface;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED)
            layout();
        if (active >= 0 && doc().read && IsWindowVisible(preview) && layoutStale())
            queueCheck(180);
        return 0;
    case WM_DPICHANGED: {
        dpi = LOWORD(w);
        fonts();
        auto r = (RECT *)l;
        SetWindowPos(hwnd, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        return 0;
    }
    case WM_PAINT:
        if (active >= 0) {
            paint();
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
    case WM_MOUSELEAVE: {
        int id = msg == WM_MOUSELEAVE ? 0 : hit({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (id != hot) {
            hot = id;
            redraw();
        }
        if (msg == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT e{sizeof(e), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&e);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        int id = hit({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (msg == WM_MBUTTONDOWN) {
            if (id >= TabId)
                closeTab(id % TabId);
        } else if (id)
            command(id);
        else if (active >= 0)
            SetFocus(view());
        return 0;
    }
    case WM_SETFOCUS:
        if (active >= 0)
            SetFocus(view());
        return 0;
    case WM_TIMER:
        if (w == 1 && busy)
            submit();
        return 0;
    case WM_APP:
        acceptJob();
        return 0;
    case WM_COMMAND:
        if ((HWND)l == issues && HIWORD(w) == LBN_SELCHANGE) {
            int i = SendMessage(issues, LB_GETCURSEL, 0, 0);
            if (i >= 0 && i < int(doc().warnings.size())) {
                int line = doc().warnings[i].line - 1;
                command(Source);
                sci(doc().edit, SCI_GOTOLINE, line);
                sci(doc().edit, SCI_SCROLLCARET);
                SetFocus(doc().edit);
            }
        }
        return 0;
    case WM_NOTIFY: {
        if (active < 0 || loading)
            break;
        auto sc = (SCNotification *)l;
        if (sc->nmhdr.hwndFrom == preview && doc().read && sc->nmhdr.code == SCN_ZOOM && layoutStale())
            queueCheck(100);
        if (sc->nmhdr.hwndFrom == doc().edit) {
            switch (sc->nmhdr.code) {
            case SCN_MODIFIED:
                ++doc().version;
                queueCheck(sci(doc().edit, SCI_GETLENGTH) > 2000000 ? 950 : 360);
                break;
            case SCN_SAVEPOINTLEFT:
            case SCN_SAVEPOINTREACHED:
                caption();
                break;
            }
        }
        if (sc->nmhdr.hwndFrom == view() &&
            (sc->nmhdr.code == SCN_ZOOM ||
             (sc->nmhdr.code == SCN_UPDATEUI && (sc->updated & SC_UPDATE_SELECTION)))) {
            RECT r{0, px(H - 30), px(W), px(H)};
            InvalidateRect(win, &r, FALSE);
        }
        break;
    }
    case WM_DROPFILES: {
        auto drop = (HDROP)w;
        for (UINT i = 0; i < DragQueryFile(drop, 0xffffffff, 0, 0); i++) {
            wchar_t path[32768];
            DragQueryFile(drop, i, path, 32768);
            openFile(path);
        }
        DragFinish(drop);
        return 0;
    }
    case WM_COPYDATA: {
        auto d = (COPYDATASTRUCT *)l;
        if (!IsWindowEnabled(hwnd) || !d || d->dwData != 1 || !d->lpData || d->cbData < 2 ||
            d->cbData > 65536 || d->cbData % 2)
            return FALSE;
        wstring path((wchar_t *)d->lpData, d->cbData / 2);
        if (path.find(L'\0') == path.npos)
            openFile(path);
        return TRUE;
    }
    case WM_CLOSE:
        for (int i = 0; i < int(tabs.size()); i++)
            if (!confirm(i))
                return 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        active = -1;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, w, l);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    instance = inst;
    int argc;
    auto args = CommandLineToArgvW(GetCommandLine(), &argc);
    HANDLE single = CreateMutex(0, TRUE, L"Local\\LeafMark.Window.1");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = nullptr;
        for (int i = 0; i < 100 && !(other = FindWindow(ClassName, 0)); i++)
            Sleep(20);
        if (!other)
            return 1;
        if (IsIconic(other))
            ShowWindow(other, SW_RESTORE);
        SetForegroundWindow(other);
        for (int i = 1; i < argc; i++) {
            wchar_t path[32768];
            DWORD n = GetFullPathName(args[i], 32768, path, 0);
            if (!n || n >= 32768)
                continue;
            COPYDATASTRUCT d{1, n * 2, path};
            if (!SendMessage(other, WM_COPYDATA, 0, (LPARAM)&d))
                FlashWindow(GetLastActivePopup(other), TRUE);
        }
        return 0;
    }
    auto getDpi = (UINT(WINAPI *)(HWND))GetProcAddress(GetModuleHandle(L"user32"), "GetDpiForWindow");
    Scintilla_RegisterClasses(inst);
    WNDCLASS cls{};
    cls.hInstance = inst;
    cls.lpszClassName = ClassName;
    cls.lpfnWndProc = proc;
    cls.hCursor = LoadCursor(0, IDC_ARROW);
    cls.hIcon = LoadIcon(inst, MAKEINTRESOURCE(101));
    RegisterClass(&cls);
    win = CreateWindow(ClassName, L"LeafMark", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                       CW_USEDEFAULT, 950, 680, 0, 0, inst, 0);
    if (!win)
        return 1;
    if (getDpi)
        dpi = getDpi(win);
    RECT work;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
    int w = min(px(1060), int(work.right - work.left) - 32),
        h = min(px(760), int(work.bottom - work.top) - 32);
    MoveWindow(win, (work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h, FALSE);
    theme = min<DWORD>(System, setting(prefs, L"Theme", System));
    applyTheme();
    DragAcceptFiles(win, TRUE);
    preview = editor(true);
    basePreview = (WNDPROC)SetWindowLongPtr(preview, GWLP_WNDPROC, (LONG_PTR)previewProc);
    issues = CreateWindow(L"LISTBOX", 0, WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0,
                          0, win, 0, inst, 0);
    findBox = CreateWindow(L"EDIT", 0, WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, win, 0, inst, 0);
    SendMessage(findBox, EM_SETLIMITTEXT, 1023, 0);
    fonts();
    applyTheme();
    for (int i = 1; i < argc; i++)
        openFile(args[i]);
    LocalFree(args);
    if (tabs.empty())
        newTab();
    thread background(worker);
    ShowWindow(win, show);
    UpdateWindow(win);
    MSG m;
    while (GetMessage(&m, 0, 0, 0) > 0) {
        if (m.hwnd == findBox &&
            (m.message == WM_RBUTTONUP ||
             (m.message == WM_KEYDOWN &&
              (m.wParam == VK_APPS || (m.wParam == VK_F10 && GetKeyState(VK_SHIFT) < 0))))) {
            Popup menu;
            menu.width = 196;
            menu.add(WM_CUT, L"剪切");
            menu.add(WM_COPY, L"复制");
            menu.add(WM_PASTE, L"粘贴");
            menu.add(EM_SETSEL, L"全选");
            auto id = menu.show(m.pt);
            if (id)
                SendMessage(findBox, id, 0, id == EM_SETSEL ? -1 : 0);
            continue;
        }
        if (active >= 0 && m.hwnd == view() &&
            (m.message == WM_RBUTTONUP ||
             (m.message == WM_KEYDOWN &&
              (m.wParam == VK_APPS || (m.wParam == VK_F10 && GetKeyState(VK_SHIFT) < 0))))) {
            command(Edit, &m.pt);
            continue;
        }
        if (m.message == WM_KEYDOWN && active >= 0) {
            int id = shortcut(m.wParam);
            if (id) {
                command(id);
                continue;
            }
        }
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    {
        lock_guard<mutex> guard(lockJobs);
        stopping = true;
    }
    wake.notify_one();
    background.join();
    Scintilla_ReleaseResources();
    CloseHandle(single);
    return 0;
}
