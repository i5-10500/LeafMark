#pragma once
#include <unordered_map>
#include "images.h"

// The worker owns its measuring context. No UI messages cross the thread boundary.
inline bool buildPage(Page &page, const string &data, const vector<Repair> &fixes,
                      const wstring &path = {}) {
    ImageLoader loader;
    page.loadImage = [&](string_view url) { return loader.get(url, path, page.width, page.em); };
    HDC dc = nullptr;
    HFONT font = nullptr;
    unordered_map<unsigned, int> widths;
    page.measure = [&](unsigned cp) {
        if (cp > 65535)
            return page.em + 1;
        auto hit = widths.find(cp);
        if (hit != widths.end())
            return hit->second;
        if (!dc) {
            dc = CreateCompatibleDC(nullptr);
            font = CreateFont(-page.em, 0, 0, 0, 500, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0,
                              L"Microsoft YaHei UI");
            SelectObject(dc, font);
        }
        wchar_t ch = wchar_t(cp);
        SIZE sz{};
        GetTextExtentPoint32W(dc, &ch, 1, &sz);
        return widths[cp] = max(1, int(sz.cx));
    };
    bool result = page.render(data, fixes);
    page.loadImage = {};
    page.measure = {};
    if (dc) {
        DeleteDC(dc);
        DeleteObject(font);
    }
    return result;
}
struct Decorations {
    vector<Page::Image> images;
    bool hasImages = false;
    vector<Page::Row> rows;
    vector<Page::Block> blocks;
    vector<Page::Anchor> anchors;
    vector<pair<int, int>> spans;
    int width = 0, em = 0, copied = -1, hovered = -1, failed = -1;
    vector<pair<RECT, int>> buttons;
} deco;
int tableWidth() {
    RECT r;
    GetWindowRect(preview, &r);
    // Reserve the scrollbar before the first page has been shown.
    return max(px(120), int(r.right - r.left) - px(54));
}
int tableEm() {
    return MulDiv(12 + int(sci(preview, SCI_GETZOOM)), dpi, 72);
}
bool layoutStale() {
    return (!deco.rows.empty() || !deco.images.empty()) &&
           (deco.width != tableWidth() || deco.em != tableEm());
}
void decorate(Page &p) {
    deco = {};
    deco.width = p.width;
    deco.images = move(p.images);
    deco.hasImages = p.hasImages;
    deco.em = p.em;
    deco.anchors = move(p.anchors);
    deco.rows = move(p.rows);
    deco.blocks = move(p.blocks);
    for (auto &row : deco.rows) {
        int line = sci(preview, SCI_LINEFROMPOSITION, row.begin);
        for (auto &stops : row.stops) {
            for (int x : stops)
                sci(preview, SCI_ADDTABSTOP, line, x);
            ++line;
        }
    }
    size_t at = 0;
    while ((at = p.styles.find(char(Page::Inline), at)) != string::npos) {
        size_t end = p.styles.find_first_not_of(char(Page::Inline), at);
        if (end == string::npos)
            end = p.styles.size();
        auto fragment = string_view(p.text).substr(at, end - at);
        if (fragment.find_first_not_of(" \t\r\n") != string_view::npos)
            deco.spans.push_back({int(at), int(end)});
        at = end;
    }
}
int topPosition(HWND h) {
    int first = sci(h, SCI_GETFIRSTVISIBLELINE);
    int line = sci(h, SCI_DOCLINEFROMVISIBLE, first);
    if (first == sci(h, SCI_VISIBLEFROMDOCLINE, line))
        return sci(h, SCI_POSITIONFROMLINE, line);
    return max(0, int(sci(h, SCI_POSITIONFROMPOINT, px(h == preview ? 16 : 72), 1)));
}
// Locate the first content fragment on the current line, including lines whose
// Markdown prefix (heading, list, quote) doesn't appear in the preview.
int mappedPosition(HWND h, unsigned pos) {
    if (!pos || deco.anchors.empty())
        return 0;
    bool read = h == preview;
    auto key = [&](const Page::Anchor &a) { return read ? a.rendered : a.source; };
    auto value = [&](const Page::Anchor &a) { return read ? a.source : a.rendered; };
    auto it = lower_bound(deco.anchors.begin(), deco.anchors.end(), pos,
                          [&](const Page::Anchor &a, unsigned p) { return key(a) < p; });
    auto line = sci(h, SCI_LINEFROMPOSITION, pos);
    if (it != deco.anchors.end() &&
        (it == deco.anchors.begin() ||
         (pos == sci(h, SCI_POSITIONFROMLINE, line) && sci(h, SCI_LINEFROMPOSITION, key(*it)) == line)))
        return value(*it);
    if (it != deco.anchors.begin()) {
        auto prev = it - 1;
        if (sci(h, SCI_LINEFROMPOSITION, key(*prev)) == line) {
            unsigned delta = pos - key(*prev);
            if (it != deco.anchors.end())
                delta = min(delta, value(*it) - value(*prev));
            return value(*prev) + delta;
        }
        if (read && it != deco.anchors.end() && sci(h, SCI_LINEFROMPOSITION, key(*it)) > line) {
            auto image =
                lower_bound(deco.images.begin(), deco.images.end(), pos,
                            [](const auto &img, unsigned location) { return img.end <= location; });
            if (image != deco.images.end() && image->begin <= pos)
                return value(*prev);
            // Additional display lines inside a table belong to the same source row.
            auto row = lower_bound(deco.rows.begin(), deco.rows.end(), pos,
                                   [](const auto &r, unsigned n) { return r.end <= n; });
            if (row != deco.rows.end() && row->begin < pos)
                return value(*prev);
        }
    }
    return it == deco.anchors.end() ? value(deco.anchors.back()) : value(*it);
}
int mappedTop(HWND h) {
    return mappedPosition(h, topPosition(h));
}
void restoreTop(HWND h, int pos) {
    pos = clamp(pos, 0, int(sci(h, SCI_GETLENGTH)));
    int line = sci(h, SCI_LINEFROMPOSITION, pos);
    int first = sci(h, SCI_VISIBLEFROMDOCLINE, line);
    sci(h, SCI_SETFIRSTVISIBLELINE, first);
    if (sci(h, SCI_GETWRAPMODE) && pos > sci(h, SCI_POSITIONFROMLINE, line)) {
        int y = sci(h, SCI_POINTYFROMPOSITION, 0, pos);
        int height = max(1, int(sci(h, SCI_TEXTHEIGHT, line)));
        if (y >= height)
            sci(h, SCI_SETFIRSTVISIBLELINE, sci(h, SCI_GETFIRSTVISIBLELINE) + y / height);
    }
}
COLORREF codePaper() {
    return dark ? RGB(33, 28, 48) : RGB(245, 249, 249);
}
COLORREF codeInk() {
    return dark ? RGB(207, 227, 255) : RGB(32, 72, 100);
}
void drawDecorations(HDC dc) {
    RECT rc;
    GetClientRect(preview, &rc);
    if (!rc.right || !rc.bottom)
        return;
    auto get = [](int m, WPARAM w = 0, LPARAM l = 0) { return int(sci(preview, m, w, l)); };
    auto xAt = [&](int p) { return get(SCI_POINTXFROMPOSITION, 0, p); };
    auto yAt = [&](int p) { return get(SCI_POINTYFROMPOSITION, 0, p); };
    int first = get(SCI_GETFIRSTVISIBLELINE), lh = max(1, get(SCI_TEXTHEIGHT));
    int top = get(SCI_POSITIONFROMLINE, get(SCI_DOCLINEFROMVISIBLE, first));
    int limit = get(SCI_POSITIONFROMLINE, get(SCI_DOCLINEFROMVISIBLE, first + rc.bottom / lh + 2) + 1);
    if (limit <= top)
        limit = get(SCI_GETLENGTH);
    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    auto stroke = dark ? RGB(83, 70, 108) : RGB(193, 211, 214);
    SelectObject(dc, GetStockObject(DC_PEN));
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    SetDCPenColor(dc, stroke);
    int left = px(16), right = rc.right - px(16);
    auto img = lower_bound(deco.images.begin(), deco.images.end(), top,
                           [](const auto &image, int pos) { return int(image.end) <= pos; });
    if (img != deco.images.end() && int(img->begin) <= limit) {
        auto memory = CreateCompatibleDC(dc);
        for (; img != deco.images.end() && int(img->begin) <= limit; ++img) {
            int rows = (img->h + lh - 1) / lh;
            int x = left + img->x, y = yAt(img->begin) + (rows * lh - img->h) / 2;
            if (y >= rc.bottom || y + img->h <= 0)
                continue;
            RECT area{x, y, x + img->w, y + img->h};
            FillRect(dc, &area, surface);
            auto old = SelectObject(memory, img->pixels->bitmap.get());
            AlphaBlend(dc, x, y, img->w, img->h, memory, 0, 0, img->pixels->w, img->pixels->h,
                       {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
            SelectObject(memory, old);
        }
        DeleteDC(memory);
    }
    auto line = [&](int x, int y, int x2, int y2) {
        MoveToEx(dc, x, y, 0);
        LineTo(dc, x2, y2);
    };
    auto row = lower_bound(deco.rows.begin(), deco.rows.end(), top,
                           [](auto &r, int p) { return int(r.end) <= p; });
    for (; row != deco.rows.end() && int(row->begin) <= limit; ++row) {
        int y = yAt(row->begin), bottom = yAt(row->end - 1) + lh;
        for (int x : row->edges)
            line(left + x, y, left + x, bottom);
        line(left, y, left + row->edges.back() + 1, y);
        line(left, bottom, left + row->edges.back() + 1, bottom);
    }
    auto span = lower_bound(deco.spans.begin(), deco.spans.end(), top,
                            [](auto &r, int p) { return r.second <= p; });
    for (; span != deco.spans.end() && span->first <= limit; ++span) {
        int a = span->first, b = span->second;
        int y = yAt(a), last = yAt(get(SCI_POSITIONBEFORE, b));
        for (int yy = max(0, y); yy <= last && yy < rc.bottom; yy += lh) {
            // A table can split a very long identifier into separate physical lines.
            // Add the visual inset on split edges without inserting copyable spaces.
            int x = yy == y ? xAt(a) - (get(SCI_GETCHARAT, a) == ' ' ? 0 : px(4)) : left - px(5);
            // The end of a visual line and the start of the next one share a byte
            // position. Request the preceding glyph's trailing edge, never the margin.
            int stop = yy == last ? b : get(SCI_POSITIONFROMPOINT, left, yy + lh + 1);
            int end = min(right, get(SCI_POINTXFROMPOSITION, 1, stop));
            if (yy < last || get(SCI_GETCHARAT, b - 1) != ' ')
                end += px(5);
            if (stop > a && end > x)
                RoundRect(dc, x, yy + px(4), end, yy + lh - px(3), px(10), px(10));
        }
    }
    deco.buttons.clear();
    auto block = lower_bound(deco.blocks.begin(), deco.blocks.end(), top,
                             [](auto &b, int p) { return int(b.end) < p; });
    auto font = CreateFont(-px(13), 0, 0, 0, 500, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                           L"Microsoft YaHei UI");
    SelectObject(dc, font);
    for (; block != deco.blocks.end() && int(block->head) <= limit; ++block) {
        int id = block - deco.blocks.begin();
        int y = max(-lh * 3, yAt(block->head)),
            bottom = min(int(rc.bottom) + lh, yAt(max(block->begin, block->end - 1)) + lh);
        int l = left - px(10), r = right + px(9);
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCPenColor(dc, codePaper());
        SetDCBrushColor(dc, codePaper());
        Rectangle(dc, l, y + lh, left, bottom);
        Rectangle(dc, right, y + lh, r, bottom);
        RoundRect(dc, l, bottom - px(3), r, bottom + px(7), px(12), px(12));
        SetDCBrushColor(dc, dark ? RGB(46, 38, 65) : RGB(231, 241, 240));
        SetDCPenColor(dc, dark ? RGB(46, 38, 65) : RGB(231, 241, 240));
        RoundRect(dc, l, y, r, y + lh, px(16), px(16));
        Rectangle(dc, l, y + lh / 2, r, y + lh);
        SetDCPenColor(dc, stroke);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, l, y, r, bottom + px(7), px(16), px(16));
        if (y < 0 || y >= rc.bottom)
            continue;
        RECT btn{r - px(86), y + px(4), r - px(7), y + lh - px(4)};
        deco.buttons.push_back({btn, id});
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc, deco.hovered == id ? hover : paper);
        RoundRect(dc, btn.left, btn.top, btn.right, btn.bottom, px(10), px(10));
        SetTextColor(dc, teal);
        DrawTextW(dc,
                  deco.copied == id            ? L"✓ 已复制"
                  : deco.failed == id          ? L"复制失败"
                  : block->begin == block->end ? L"空代码"
                                               : L"复制",
                  -1, &btn, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        wchar_t lang[80] = {};
        if (!block->lang.empty())
            MultiByteToWideChar(CP_UTF8, 0, block->lang.data(), min(78, int(block->lang.size())), lang, 79);
        RECT title{left + px(2), y, btn.left - px(8), y + lh};
        SetTextColor(dc, gray);
        DrawTextW(dc, *lang ? lang : L"代码", -1, &title,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, saved);
    DeleteObject(font);
}
WNDPROC basePreview;
LRESULT CALLBACK previewProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        auto result = CallWindowProc(basePreview, h, msg, w, l);
        if (!deco.blocks.empty() || !deco.rows.empty() || !deco.spans.empty() || !deco.images.empty()) {
            auto dc = msg == WM_PAINT ? GetDC(h) : (HDC)w;
            drawDecorations(dc);
            if (msg == WM_PAINT)
                ReleaseDC(h, dc);
        }
        return result;
    }
    if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN || msg == WM_MOUSELEAVE) {
        POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int id = -1;
        if (msg != WM_MOUSELEAVE)
            for (auto &pair : deco.buttons)
                if (PtInRect(&pair.first, point))
                    id = pair.second;
        if (deco.hovered != id) {
            deco.hovered = id;
            InvalidateRect(h, 0, FALSE);
        }
        if (id >= 0 && !GetCapture()) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
            TrackMouseEvent(&track);
            if (msg == WM_LBUTTONDOWN) {
                auto &b = deco.blocks[id];
                if (b.begin == b.end)
                    return 0;
                auto previous = GetClipboardSequenceNumber();
                sci(h, SCI_COPYRANGE, b.begin, b.end);
                bool success = GetClipboardSequenceNumber() != previous && GetClipboardOwner() == h;
                deco.copied = success ? id : -1;
                deco.failed = success ? -1 : id;
                SetTimer(h, 9341, 1450, 0);
                InvalidateRect(h, 0, FALSE);
            }
            return 0;
        }
    }
    if (msg == WM_TIMER && w == 9341) {
        KillTimer(h, w);
        deco.failed = deco.copied = -1;
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    return CallWindowProc(basePreview, h, msg, w, l);
}
