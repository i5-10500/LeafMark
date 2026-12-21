#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <string_view>
#include "md4c.h"
using namespace std;

struct Issue {
    int line;
    const wchar_t *message;
};
struct Repair {
    size_t from, at;
    string marker;
    int line;
};
inline vector<Issue> check(string_view s, vector<Repair> *fixes = nullptr) {
    vector<Issue> out;
    int line = 0, start = 0;
    size_t length = 0;
    char fence = 0;
    size_t total = s.size(), from = 0, boundary = 0, blank = 0, limit = 0;
    auto input = s;
    int headingLine = 0, blankLine = 0, limitLine = 0;
    size_t fallback = 0;
    size_t lastTick = s.rfind("```"), lastTilde = s.rfind("~~~");
    if (lastTick == s.npos)
        lastTick = 0;
    if (lastTilde == s.npos)
        lastTilde = 0;
    bool gap = false;
    auto recover = [&](size_t at) {
        if (out.size() < 1000)
            out.push_back({start, L"代码块缺少结束标记，预览已尝试恢复"});
        if (fixes)
            fixes->push_back({from, at, string(length, fence), start});
        fence = 0;
    };
    for (;;) {
        while (!s.empty()) {
            size_t offset = total - s.size();
            auto end = s.find_first_of("\r\n");
            auto t = s.substr(0, end);
            if (end == s.npos)
                s = {};
            else
                s.remove_prefix(end + 1 + (s[end] == '\r' && end + 1 < s.size() && s[end + 1] == '\n'));
            ++line;
            auto i = t.find_first_not_of(' ');
            if (fence && line - start == 2)
                fallback = offset;
            if (fence && line - start >= 48 && !limit) {
                limit = offset;
                limitLine = line;
            }
            if (i > 3) {
                gap = i == t.npos;
                continue;
            }
            t.remove_prefix(i);
            char c = t[0];
            auto n = t.find_first_not_of(c);
            if (n == t.npos)
                n = t.size();
            if (fence) {
                if (c == fence && n >= length && t.find_first_not_of(" \t", n) == t.npos) {
                    fence = 0;
                    continue;
                }
                bool heading = c == '#' && n <= 6 && n < t.size() && (t[n] == ' ' || t[n] == '\t');
                if (heading && !boundary) {
                    boundary = offset;
                    headingLine = line;
                }
                if (gap && !blank) {
                    blank = offset;
                    blankLine = line;
                }
                if ((fence == '~' ? lastTilde : lastTick) < offset && (heading || limit)) {
                    recover(offset);
                }
                gap = false;
                // A second language-labelled opener after a section is a strong restart signal.
                if (fence && boundary && c == fence && n == length && n < t.size() &&
                    isalpha((unsigned char)t[n]))
                    recover(boundary);
                else if (fence)
                    continue;
            }
            if ((c == '~' || c == '`') && n >= 3 && (c != '`' || t.find('`', n) == t.npos)) {
                fence = c;
                start = line;
                length = n;
                from = offset;
                boundary = blank = limit = fallback = 0;
                gap = false;
                continue;
            }
            if (out.size() >= 1000)
                continue;
            if (c == '#' && n > 6)
                out.push_back({line, L"标题最多支持六级"});
            else if (c == '#' && n < t.size() && t[n] != ' ' && t[n] != '\t')
                out.push_back({line, L"标题标记 # 后缺少空格"});
            if (t.size() >= 3 && t.back() == ' ' && t[t.size() - 2] != ' ')
                out.push_back({line, L"行尾有一个多余空格"});
            auto link = t.find("](");
            if (link != t.npos && t.find('[') < link && t.find(')', link) == t.npos &&
                t.find('`') == t.npos)
                out.push_back({line, L"链接可能缺少右括号 )"});
        }
        if (!fence)
            break;
        auto at = boundary ? boundary : blank ? blank : fallback ? fallback : total;
        if (limit && at > limit)
            at = blank && blank < limit ? blank : limit;
        recover(at);
        if (at == total || (fixes && fixes->size() >= 1000))
            break;
        line = (at == boundary   ? headingLine
                : at == blank    ? blankLine
                : at == fallback ? start + 2
                                 : limitLine) -
               1;
        s = input.substr(at);
    }
    if (out.size() > 1000)
        out.resize(1000);
    return out;
}

// One style byte per UTF-8 byte.
struct Page {
    enum Style {
        Body = 0,
        Bold = 1,
        Italic = 2,
        Both = 3,
        Link = 4,
        Code,
        Quote,
        Bullet,
        H1,
        H2,
        H3,
        Muted
    };
    string text, styles;
    int style = Body;
    vector<int> spans, lists;
    int quote = 0;
    void put(string_view t, int st = -1) {
        text.append(t);
        styles.append(t.size(), char(st < 0 ? style : st));
    }
    void newline() {
        if (!text.empty() && text.back() != '\n')
            put("\n");
    }
    static int enter(MD_BLOCKTYPE b, void *d, void *ctx) {
        auto &p = *(Page *)ctx;
        switch (b) {
        case MD_BLOCK_H:
            p.newline();
            p.style = H1 + min(2u, ((MD_BLOCK_H_DETAIL *)d)->level - 1);
            break;
        case MD_BLOCK_QUOTE:
            p.quote++;
            p.style = Quote;
            break;
        case MD_BLOCK_P:
            if (p.quote)
                p.put("▎ ", Bullet);
            break;
        case MD_BLOCK_CODE:
            p.newline();
            p.style = Code;
            break;
        case MD_BLOCK_HR:
            p.put("────────────────────────", Muted);
            break;
        case MD_BLOCK_UL:
            p.lists.push_back(-1);
            break;
        case MD_BLOCK_OL:
            p.lists.push_back(((MD_BLOCK_OL_DETAIL *)d)->start);
            break;
        case MD_BLOCK_LI: {
            p.newline();
            p.put(string(min<size_t>(24, p.lists.size() - 1) * 4, ' '));
            auto li = (MD_BLOCK_LI_DETAIL *)d;
            int &num = p.lists.back();
            if (li->is_task)
                p.put(li->task_mark == ' ' ? "☐  " : "☑  ", Bullet);
            else if (num < 0)
                p.put("•  ", Bullet);
            else
                p.put(to_string(num++) + ".  ", Bullet);
            break;
        }
        case MD_BLOCK_TH:
            p.style = Bold;
            break;
        default:
            break;
        }
        return 0;
    }
    static int leave(MD_BLOCKTYPE b, void *, void *ctx) {
        auto &p = *(Page *)ctx;
        switch (b) {
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
            p.lists.pop_back();
            if (!p.lists.empty())
                return 0;
            break;
        case MD_BLOCK_QUOTE:
            --p.quote;
            break;
        case MD_BLOCK_LI:
        case MD_BLOCK_TR:
            p.newline();
            return 0;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            p.put("    │    ", Muted);
            p.style = Body;
            return 0;
        case MD_BLOCK_H:
        case MD_BLOCK_P:
        case MD_BLOCK_HR:
        case MD_BLOCK_CODE:
        case MD_BLOCK_TABLE:
            break;
        default:
            return 0;
        }
        p.newline();
        p.style = p.quote ? Quote : Body;
        if (b == MD_BLOCK_CODE) {
            while (p.text.size() > 1 && p.text.back() == '\n' && p.text[p.text.size() - 2] == '\n') {
                p.text.pop_back();
                p.styles.pop_back();
            }
            if (!p.styles.empty())
                p.styles.back() = Body;
        }
        if (p.lists.empty() && b != MD_BLOCK_H && p.text.size() > 1 && p.text[p.text.size() - 2] != '\n')
            p.put("\n");
        return 0;
    }
    static int open(MD_SPANTYPE b, void *, void *ctx) {
        auto &p = *(Page *)ctx;
        p.spans.push_back(p.style);
        if (b == MD_SPAN_A)
            p.style = Link;
        if (b == MD_SPAN_IMG) {
            p.style = Muted;
            p.put("[图片 · ");
        }
        if (b == MD_SPAN_CODE)
            p.style = Code;
        if (b == MD_SPAN_DEL)
            p.style = Muted;
        if (b == MD_SPAN_EM && p.style <= Both)
            p.style |= Italic;
        if (b == MD_SPAN_STRONG && p.style <= Both)
            p.style |= Bold;
        return 0;
    }
    static int close(MD_SPANTYPE b, void *, void *ctx) {
        auto &p = *(Page *)ctx;
        if (b == MD_SPAN_IMG)
            p.put("]");
        p.style = p.spans.back();
        p.spans.pop_back();
        return 0;
    }
    static int write(MD_TEXTTYPE b, const char *s, MD_SIZE n, void *ctx) {
        string_view t(s, n);
        if (b == MD_TEXT_BR || b == MD_TEXT_SOFTBR)
            t = "\n";
        if (b == MD_TEXT_ENTITY) {
            if (t == "&amp;")
                t = "&";
            else if (t == "&lt;")
                t = "<";
            else if (t == "&gt;")
                t = ">";
            else if (t == "&quot;")
                t = "\"";
            else if (t == "&nbsp;")
                t = " ";
        }
        ((Page *)ctx)->put(t);
        return 0;
    }
    bool parse(string_view s) {
        MD_PARSER m{};
        m.flags = MD_DIALECT_GITHUB | MD_FLAG_NOHTML;
        m.enter_block = enter;
        m.leave_block = leave;
        m.enter_span = open;
        m.leave_span = close;
        m.text = write;
        return md_parse(s.data(), s.size(), &m, this) == 0;
    }
    bool render(string_view s, const vector<Repair> &fixes) {
        size_t pos = 0;
        bool clean = true;
        auto section = [&](auto &&self, string_view part, int depth) -> void {
            size_t before = text.size();
            if (!parse(part)) {
                text.resize(before);
                styles.resize(before);
                style = Body;
                quote = 0;
                spans.clear();
                lists.clear();
                auto cut = part.find('\n', part.size() / 2);
                if (depth < 10 && cut != part.npos && cut + 1 < part.size()) {
                    self(self, part.substr(0, cut + 1), depth + 1);
                    self(self, part.substr(cut + 1), depth + 1);
                } else {
                    put(part);
                    newline();
                    clean = false;
                }
            }
        };
        for (auto &f : fixes) {
            if (f.at < s.size()) {
                string repaired(s.substr(pos, f.at - pos));
                repaired += f.marker + "\n";
                section(section, repaired, 0);
                pos = f.at;
            }
        }
        section(section, s.substr(pos), 0);
        return clean;
    }
};
