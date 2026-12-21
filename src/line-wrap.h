#ifndef LEAFMARK_LINE_WRAP_H
#define LEAFMARK_LINE_WRAP_H
#include <string_view>

// Both the reading control and pre-wrapped table cells use the same UTF-8
// boundaries. positions[i] is the measured advance before byte i.
namespace LeafMark {
template <class Style, class Distance, class Emit>
void wrap(const char *text, const Style *styles, const Distance *positions, int size, int width,
          Emit onBreak) {
    constexpr unsigned char inlineStyle = 12; // Page::Inline
    const auto *bytes = reinterpret_cast<const unsigned char *>(text);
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
    for (int p = 0; p < size;) {
        int next = p + 1;
        int ch = bytes[p];
        if (ch >= 192) {
            ch &= ch < 224 ? 31 : ch < 240 ? 15 : 7;
            while (next < size && (bytes[next] & 0xc0) == 0x80)
                ch = (ch << 6) | (bytes[next++] & 63);
        }
        const bool code = styles[p] == inlineStyle;
        const bool wasCode = p && styles[p - 1] == inlineStyle;
        // A short inline span, including its padding, behaves like one word.
        // Closing punctuation stays with that word. CJK prose may break between glyphs.
        if (p > start && !(code && wasCode) && (!closing(ch) || code) && (!opening(prev) || wasCode) &&
            (code != wasCode || prev == ' ' || prev == '\t' || cjk(prev) || cjk(ch))) {
            best = p;
        }
        if (positions[next] - positions[start] > width && p > start) {
            int cut = best > start ? best : p;
            // A span wider than the entire viewport must split. Keep the final padding
            // with at least one visible character, even when it alone would overflow.
            if (cut == p && wasCode &&
                ((code && ch == ' ' && (next == size || styles[next] != inlineStyle)) ||
                 (!code && closing(ch)))) {
                int last = p;
                while (last > start && bytes[last - 1] == ' ')
                    --last;
                if (last > start) {
                    --last;
                    while (last > start && (bytes[last] & 0xc0) == 0x80)
                        --last;
                    if (last > start)
                        cut = last;
                }
            }
            onBreak(cut);
            start = best = cut;
            p = cut;
            prev = 0;
            continue;
        }
        prev = ch;
        p = next;
    }
}
} // namespace LeafMark
#endif
