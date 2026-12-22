// Run against real Scintilla controls without replacing the desktop clipboard.
#include "../src/main.cpp"
#include <cassert>
#include <iostream>

static WNDPROC original;
static string copied;
static LRESULT CALLBACK capture(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == SCI_COPYRANGE) {
        copied = source(h).substr(w, l - w);
        return 0;
    }
    return CallWindowProc(original, h, msg, w, l);
}

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    instance = GetModuleHandle(nullptr);
    Scintilla_RegisterClasses(instance);
    win = CreateWindow(L"STATIC", L"", WS_POPUP, 0, 0, 900, 900, 0, 0, instance, 0);
    applyTheme();
    preview = editor(true);
    MoveWindow(preview, 0, 0, 760, 850, FALSE);
    original = (WNDPROC)SetWindowLongPtr(preview, GWLP_WNDPROC, (LONG_PTR)capture);
    basePreview = (WNDPROC)SetWindowLongPtr(preview, GWLP_WNDPROC, (LONG_PTR)previewProc);
    wchar_t absolute[32768];
    assert(GetFullPathNameW(L"tests\\sample.md", 32768, absolute, nullptr));
    auto path = localImagePath("../docs/dayConfirm.png", absolute);
    assert(!path.empty());
    assert(localImagePath("../docs/中文%20图片.png", absolute).find(L"中文 图片.png") != wstring::npos);
    assert(localImagePath("../docs/dayConfirm.png", L"").empty());
    for (auto uri : {"https://example.com/image.png", "//server/share/image.png", "file://server/img.png",
                     "C:relative.png", "%00.png", "file:///"})
        assert(localImagePath(uri, absolute).empty());
    char utf8[32768];
    assert(WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, utf8, sizeof(utf8), 0, 0));
    string fileUri = utf8;
    replace(fileUri.begin(), fileUri.end(), '\\', '/');
    assert(localImagePath("file:///" + fileUri, L"") == path);
    Page pics;
    pics.width = 260;
    pics.lineHeight = 40;
    string body = string("![相对](../docs/dayConfirm.png)\n\n![绝对](<") + utf8 +
                  ">)\n\n|图片|说明|\n|---|---|\n|![缩略](<file:///" + fileUri +
                  ">)|成功|\n\n![缺图](./missing.png)\n\n![远程](https://example.com/file.png)\n\n后文\n";
    assert(buildPage(pics, body, {}, absolute));
    assert(pics.images.size() == 3 && pics.rows.size() == 2);
    assert(pics.images[0].w == 260 && pics.images[0].h > 0 && pics.images[2].w < 260);
    assert(pics.images[0].pixels == pics.images[1].pixels &&
           pics.images[2].pixels == pics.images[0].pixels);
    assert(pics.text.find("缺图") != string::npos && pics.text.find("远程") != string::npos &&
           pics.text.find("后文") != string::npos);
    assert(pics.text.find("缩略") == string::npos && pics.text.size() == pics.styles.size());
    decorate(pics);
    auto inside = deco.images[0].begin + 1;
    sci(preview, SCI_SETREADONLY, false);
    sci(preview, SCI_SETTEXT, 0, (LPARAM)pics.text.c_str());
    assert(mappedPosition(preview, inside) == int(body.find("../docs/")));
    sci(preview, SCI_CLEARALL);
    cout << "PASS | local image paths, decoding, scaling, cache, table, fallback and source mapping\n";
    Page page;
    page.width = tableWidth();
    page.em = tableEm();
    string src =
        "## Heading\n\n|a|b|\n|--|--:|\n|1|2|\n\n```cpp\n  你好\n\n    42\n```\n\n~~~\nsecond\n~~~\n";
    for (int i = 0; i < 100; ++i)
        src += "\n\n## Section " + to_string(i) + "\n\n\n\nText\n";
    assert(buildPage(page, src, {}));
    assert(page.blocks.size() == 2 && page.rows.size() == 2);
    auto ed = editor(false);
    MoveWindow(ed, 0, 0, 760, 850, FALSE);
    sci(ed, SCI_SETTEXT, 0, (LPARAM)src.c_str());
    sci(preview, SCI_SETREADONLY, false);
    sci(preview, SCI_SETTEXT, 0, (LPARAM)page.text.c_str());
    sci(preview, SCI_STARTSTYLING, 0);
    sci(preview, SCI_SETSTYLINGEX, page.styles.size(), (LPARAM)page.styles.data());
    sci(preview, SCI_SETREADONLY, true);
    decorate(page);
    auto dc = GetDC(preview);
    drawDecorations(dc);
    ReleaseDC(preview, dc);
    assert(deco.buttons.size() == 2);
    for (auto &button : deco.buttons) {
        auto r = button.first;
        SendMessage(preview, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(r.left + 5, r.top + 5));
        assert(copied == (button.second ? "second\n" : "  你好\n\n    42\n"));
    }
    for (int i : {1, 25, 50, 72}) {
        auto heading = "Section " + to_string(i) + "\n";
        auto s = src.find(heading), r = page.text.find(heading);
        assert(mappedPosition(ed, s - 3) == int(r));
        assert(mappedPosition(preview, r) == int(s));
    }
    // Keep short inline spans and full-width punctuation on the same visual row.
    // Sweep the right edge across every part of a span, including its padding.
    Page wrapPage;
    string example =
        "示例组件 `drawFrame()` / `apply()` / `preview.js`，这里的中文正文需要在可用空间内继续排版。";
    const string longPath(174, 'x');
    example += "\n\n`" + longPath + "`，继续。";
    assert(buildPage(wrapPage, example, {}));
    sci(preview, SCI_SETREADONLY, false);
    sci(preview, SCI_CLEARALL);
    sci(preview, SCI_SETTEXT, 0, (LPARAM)wrapPage.text.c_str());
    sci(preview, SCI_STARTSTYLING, 0);
    sci(preview, SCI_SETSTYLINGEX, wrapPage.styles.size(), (LPARAM)wrapPage.styles.data());
    sci(preview, SCI_SETREADONLY, true);
    decorate(wrapPage);
    assert(deco.spans.size() == 4);
    auto yAt = [](int p) { return sci(preview, SCI_POINTYFROMPOSITION, 0, p); };
    int breaks = 0;
    for (int width = 180; width <= 920; width += 5) {
        MoveWindow(preview, 0, 0, width, 850, FALSE);
        auto dc = GetDC(preview);
        SendMessage(preview, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
        ReleaseDC(preview, dc);
        for (int i = 0; i < 3; ++i) {
            auto span = deco.spans[i];
            assert(yAt(span.first) == yAt(span.second - 1));
            auto start = sci(preview, SCI_POINTXFROMPOSITION, 0, span.first);
            auto end = sci(preview, SCI_POINTXFROMPOSITION, 1, span.second);
            assert(end > start && end - start < 180);
            if (yAt(span.second) != yAt(span.first))
                ++breaks;
        }
        auto comma = deco.spans[2].second;
        assert(yAt(comma) == yAt(comma - 1));
        if (width >= 640)
            assert(yAt(comma) == yAt(comma + 3));
        auto longSpan = deco.spans.back();
        assert(yAt(longSpan.first) < yAt(longSpan.second - 1));
        assert(yAt(longSpan.second - 2) == yAt(longSpan.second - 1));
        assert(yAt(longSpan.second - 1) == yAt(longSpan.second));
    }
    assert(breaks > 0);
    cout << "PASS | 149 widths, trailing edge, CJK punctuation and long spans\n";
    DestroyWindow(win);
    Scintilla_ReleaseResources();
    CoUninitialize();
    cout << "PASS | copy ranges, UTF-8, indentation, blank lines, both scroll directions\n";
}
