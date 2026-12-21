#pragma once

// Painted in the same logical coordinates and palette as the tab strip.
struct Choice {
    int id;
    wstring label;
    bool checked = false;
    RECT area{};
};
struct Popup {
    vector<Choice> rows;
    wstring message;
    bool modal = false, overwrite = false;
    int width = 270, height = 0, cursor = -1, over = -1, top = 0, capacity = 0, answer = 0;
    bool finished = false;
    HWND handle = nullptr;

    void add(int id, wstring text, bool checked = false) { rows.push_back({id, move(text), checked}); }
    void arrange() {
        for (auto &row : rows)
            row.area = {};
        if (modal) {
            width = 432;
            height = 206;
            int x = width - 22 - int(rows.size()) * 106 + 8;
            for (auto &row : rows) {
                row.area = {x, 149, x + 98, 185};
                x += 106;
            }
            return;
        }
        long y = 7;
        for (int i = top; i < min(int(rows.size()), top + capacity); i++) {
            auto &row = rows[i];
            long h = row.id ? 35 : 11;
            row.area = {7, y, width - 7, y + h};
            y += h;
        }
        height = y + 7;
    }
    void paint() {
        PAINTSTRUCT ps;
        auto target = BeginPaint(handle, &ps);
        HDC dc = CreateCompatibleDC(target);
        auto bitmap = CreateCompatibleBitmap(target, px(width), px(height));
        auto old = SelectObject(dc, bitmap);
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 96, 96, 0);
        SetViewportExtEx(dc, dpi, dpi, 0);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, GetStockObject(NULL_PEN));
        auto box = [&](int x, int y, int w, int h, COLORREF color, int r) {
            auto b = CreateSolidBrush(color);
            auto save = SelectObject(dc, b);
            RoundRect(dc, x, y, x + w + 1, y + h + 1, r * 2, r * 2);
            SelectObject(dc, save);
            DeleteObject(b);
        };
        auto label = [&](RECT r, const wstring &text, HFONT f, COLORREF color, UINT align = DT_LEFT) {
            SetTextColor(dc, color);
            SelectObject(dc, f);
            DrawText(dc, text.c_str(), -1, &r,
                     align | DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        };
        box(0, 0, width, height, border, 0);
        box(1, 1, width - 2, height - 2, paper, 11);
        if (modal) {
            bool confirm = rows.size() > 1;
            box(22, 21, 36, 36, mint, 11);
            label({22, 21, 58, 57}, confirm ? L"\uE74E" : L"\uE7BA", symbol, confirm ? teal : red,
                  DT_CENTER);
            label({71, 20, width - 22, 57},
                  overwrite ? L"替换已有文件？"
                  : confirm ? L"是否保存更改？"
                            : L"操作未完成",
                  heavy, ink);
            if (confirm) {
                label({23, 66, width - 22, 95}, message, ui, ink);
                label({23, 94, width - 22, 119},
                      overwrite ? L"此位置已有同名文件，替换后原内容将丢失。"
                                : L"选择“不保存”将丢弃本次修改。",
                      ui, gray);
            } else {
                RECT r{23, 66, width - 22, 125};
                SetTextColor(dc, gray);
                SelectObject(dc, ui);
                DrawText(dc, message.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
            box(1, 130, width - 2, height - 131, pale, 10);
            box(1, 130, width - 2, 12, pale, 0);
            box(1, 130, width - 2, 1, border, 0);
        }
        for (int i = 0; i < int(rows.size()); i++) {
            auto &row = rows[i];
            auto r = row.area;
            if (!r.right)
                continue;
            if (!row.id) {
                box(16, r.top + 5, width - 32, 1, border, 0);
                continue;
            }
            bool focus = i == cursor, highlight = over == i;
            if (modal) {
                if (focus)
                    box(r.left - 3, r.top - 3, 104, 42, teal, 9);
                if (focus)
                    box(r.left - 2, r.top - 2, 102, 40, pale, 8);
                box(r.left, r.top, 98, 36, i == 0 ? teal : highlight ? hover : border, 7);
                if (i && !highlight)
                    box(r.left + 1, r.top + 1, 96, 34, paper, 6);
                label(r, row.label, ui, i ? ink : paper, DT_CENTER);
                continue;
            }
            if (highlight || (over < 0 && focus))
                box(7, r.top, width - 14, 34, hover, 6);
            auto sep = row.label.find('\t');
            if (row.checked)
                label({10, r.top, 39, r.bottom}, L"\uE73E", symbol, teal, DT_CENTER);
            if (row.id >= UseLight && row.id <= UseSystem) {
                const wchar_t *icons[] = {L"\uE706", L"\uE708", L"\uE7F4"};
                label({41, r.top, 65, r.bottom}, icons[row.id - UseLight], symbol, gray, DT_CENTER);
                r.left = 75;
            } else
                r.left = 42;
            r.right = width - (sep == wstring::npos ? 18 : 112);
            label(r, row.label.substr(0, sep), ui, row.checked ? teal : ink);
            if (sep != wstring::npos)
                label({width - 110, r.top, width - 19, r.bottom}, row.label.substr(sep + 1), small, gray,
                      DT_RIGHT);
        }
        if (!modal && capacity < int(rows.size())) {
            int track = height - 20;
            box(width - 6, 10 + track * top / rows.size(), 3, max(6, int(track * capacity / rows.size())),
                gray, 2);
        }
        SetMapMode(dc, MM_TEXT);
        BitBlt(target, 0, 0, px(width), px(height), dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        EndPaint(handle, &ps);
    }
    void finish(int id) {
        answer = id;
        finished = true;
    }
    void step(int delta) {
        int n = rows.size();
        if (cursor < 0 && delta < 0)
            cursor = 0;
        do {
            cursor = (cursor + n + delta) % n;
        } while (!rows[cursor].id);
        if (!modal)
            top = clamp(top, max(0, cursor - capacity + 1), cursor);
        arrange();
        over = -1;
        InvalidateRect(handle, 0, FALSE);
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCCREATE)
            SetWindowLongPtr(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
        auto self = (Popup *)GetWindowLongPtr(h, GWLP_USERDATA);
        if (!self)
            return DefWindowProc(h, m, w, l);
        auto &p = *self;
        switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            p.paint();
            return 0;
        case WM_CLOSE:
            p.finish(0);
            return 0;
        case WM_ACTIVATE:
            if (!p.finished && !p.modal && LOWORD(w) == WA_INACTIVE)
                p.finish(0);
            break;
        case WM_MOUSEWHEEL:
            if (!p.modal && p.capacity < int(p.rows.size())) {
                p.top = clamp(p.top + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -3 : 3), 0,
                              int(p.rows.size()) - p.capacity);
                p.arrange();
                p.over = p.cursor = -1;
                InvalidateRect(h, 0, FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            p.over = -1;
            InvalidateRect(h, 0, FALSE);
            return 0;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP: {
            POINT point{dip(GET_X_LPARAM(l)), dip(GET_Y_LPARAM(l))};
            int at = -1;
            for (int i = 0; i < int(p.rows.size()); ++i)
                if (p.rows[i].id && PtInRect(&p.rows[i].area, point))
                    at = i;
            if (m == WM_LBUTTONDOWN && at >= 0)
                p.cursor = at;
            if (m == WM_LBUTTONUP && at >= 0 && p.cursor == at)
                p.finish(p.rows[at].id);
            if (p.over != at || m == WM_LBUTTONDOWN) {
                p.over = at;
                InvalidateRect(h, 0, FALSE);
            }
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_KEYDOWN:
            switch (w) {
            case VK_ESCAPE:
                p.finish(0);
                break;
            case VK_TAB:
                p.step(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
                break;
            case VK_UP:
            case VK_LEFT:
                p.step(-1);
                break;
            case VK_DOWN:
            case VK_RIGHT:
                p.step(1);
                break;
            case VK_HOME:
                p.cursor = -1;
                p.step(1);
                break;
            case VK_END:
                p.cursor = 0;
                p.step(-1);
                break;
            case VK_SPACE:
            case VK_RETURN:
                if (p.cursor >= 0)
                    p.finish(p.rows[p.cursor].id);
                break;
            }
            return 0;
        }
        return DefWindowProc(h, m, w, l);
    }
    int show(POINT at) {
        const wchar_t *name = L"LeafMark.Flyout";
        WNDCLASS cls{};
        cls.hInstance = instance;
        cls.lpszClassName = name;
        cls.lpfnWndProc = proc;
        cls.hCursor = LoadCursor(0, IDC_ARROW);
        cls.style = CS_DROPSHADOW;
        RegisterClass(&cls);
        RECT owner;
        GetWindowRect(win, &owner);
        if (modal) {
            at.x = (owner.left + owner.right) / 2;
            at.y = (owner.top + owner.bottom) / 2;
            cursor = overwrite ? 1 : 0;
        }
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfo(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
        RECT work = monitor.rcWork;
        capacity = max(1, (dip(work.bottom - work.top) - 36) / 35);
        arrange();
        int w = px(width), h = px(height);
        int x = clamp(int(at.x) - (modal ? w / 2 : 0), int(work.left),
                      max(int(work.left), int(work.right) - w));
        int y =
            clamp(int(at.y) - (modal ? h / 2 : 0), int(work.top), max(int(work.top), int(work.bottom) - h));
        HWND previous = GetFocus();
        handle = CreateWindowEx(WS_EX_TOOLWINDOW, name, modal ? L"LeafMark 提示" : L"LeafMark 菜单",
                                WS_POPUP, x, y, w, h, win, 0, instance, this);
        if (!handle)
            return 0;
        SetWindowRgn(handle, CreateRoundRectRgn(0, 0, w + 1, h + 1, px(24), px(24)), FALSE);
        if (modal)
            EnableWindow(win, FALSE);
        ShowWindow(handle, SW_SHOW);
        SetFocus(handle);
        UpdateWindow(handle);
        MSG msg;
        while (!finished) {
            if (GetMessage(&msg, 0, 0, 0) <= 0) {
                PostQuitMessage(0);
                break;
            }
            if (msg.hwnd != handle && (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN ||
                                       msg.message == WM_NCLBUTTONDOWN || msg.message == WM_CLOSE)) {
                if (!modal) {
                    if (msg.message == WM_CLOSE)
                        PostMessage(win, WM_CLOSE, 0, 0);
                    break;
                }
                continue;
            }
            if (msg.hwnd != handle && msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST)
                msg.hwnd = handle;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        bool restore = GetActiveWindow() == handle;
        if (modal)
            EnableWindow(win, TRUE);
        DestroyWindow(handle);
        if (restore && win) {
            SetActiveWindow(win);
            SetFocus(IsWindowVisible(previous) ? previous : win);
        }
        hot = 0;
        redraw();
        return answer;
    }
};

int prompt(wstring text, bool confirm = false) {
    Popup p;
    p.modal = true;
    p.message = move(text);
    if (confirm) {
        p.add(IDYES, L"保存");
        p.add(IDNO, L"不保存");
        p.add(IDCANCEL, L"取消");
    } else
        p.add(IDOK, L"知道了");
    return p.show({0, 0});
}
bool allowReplace(const wstring &path) {
    Popup p;
    p.modal = p.overwrite = true;
    p.message = nameOf(path);
    p.add(IDYES, L"替换");
    p.add(IDCANCEL, L"取消");
    return p.show({0, 0}) == IDYES;
}
