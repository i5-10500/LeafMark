// Included inside Scintilla's EditView::LayoutLine, after glyph measurement.
// LeafMark uses this wrap mode only in the UTF-8 reading view.
if (vstyle.wrapState == WrapMode::whitespace) {
    constexpr unsigned char inlineStyle = 12; // Page::Inline
    const auto *bytes = reinterpret_cast<const unsigned char *>(ll->chars.get());
    const int size = ll->numCharsBeforeEOL;
    auto cjk = [](int cp) {
        return (cp >= 0x2e80 && cp <= 0xa4cf) || (cp >= 0xac00 && cp <= 0xd7af) ||
               (cp >= 0xf900 && cp <= 0xfaff) || (cp >= 0xff01 && cp <= 0xff60) ||
               (cp >= 0x20000 && cp <= 0x323af);
    };
    auto closing = [](int cp) {
        constexpr std::u32string_view marks = U"，。！？、：；）］｝】》〉」』”’…％,.!?:;)]}%";
        return marks.find(cp) != marks.npos;
    };
    auto opening = [](int cp) {
        constexpr std::u32string_view marks = U"（［｛【《〈「『“‘([{";
        return marks.find(cp) != marks.npos;
    };

    int start = 0, best = 0, prev = 0;
    ll->lines = 1;
    for (int p = 0; p < size;) {
        const int length = int(UTF8BytesOfLead[bytes[p]]);
        const int next = std::min(size, p + length);
        const int ch = p + length <= size ? UnicodeFromUTF8(bytes + p) : 0xfffd;
        const bool code = ll->styles[p] == inlineStyle;
        const bool wasCode = p && ll->styles[p - 1] == inlineStyle;
        // A short inline span, including its padding, behaves like one word.
        // Closing punctuation stays with that word. CJK prose may break between glyphs.
        if (p > start && !(code && wasCode) && (!closing(ch) || code) &&
            (!opening(prev) || wasCode) &&
            (code != wasCode || prev == ' ' || prev == '\t' || cjk(prev) || cjk(ch))) {
            best = p;
        }
        if (ll->positions[next] - ll->positions[start] > width && p > start) {
            int cut = best > start ? best : p;
            // A span wider than the entire viewport must split. Keep the final padding
            // with at least one visible character, even when it alone would overflow.
            if (cut == p && wasCode &&
                ((code && ch == ' ' && (next == size || ll->styles[next] != inlineStyle)) ||
                 (!code && closing(ch)))) {
                int last = p;
                while (last > start && bytes[last-1] == ' ') --last;
                if (last > start) {
                    --last;
                    while (last > start && UTF8IsTrailByte(bytes[last])) --last;
                    if (last > start) cut = last;
                }
            }
            ll->SetLineStart(ll->lines++, cut);
            start = best = cut;
            p = cut;
            prev = 0;
            continue;
        }
        prev = ch;
        p = next;
    }
    ll->validity = LineLayout::ValidLevel::lines;
    return;
}
