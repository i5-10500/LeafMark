#include <cassert>
#include <chrono>
#include <iostream>
#include "../src/markdown.h"
using Clock = chrono::steady_clock;
int main() {
    auto test = [](string s, int count, int style) {
        const auto original = s;
        vector<Repair> fixes;
        auto issues = check(s, &fixes);
        assert(int(issues.size()) == count);
        Page p;
        assert(p.render(s, fixes));
        assert(s == original && p.text.size() == p.styles.size());
        auto at = p.text.find("后文");
        assert(at != string::npos && p.styles[at] == style);
    };
    test("```cpp\nx\n\n## 后文\n**ok**", 1, Page::H2);
    test("~~~js\r\nx\r\n# 后文\r\n", 1, Page::H1);
    test("```\na\n\n**后文**", 1, Page::Bold);
    test("```\n# 后文\n```\n", 0, Page::Code);
    test("````md\n```\n# 后文\n```\n````\n", 0, Page::Code);
    test("```js\nx\n## 后文\n```py\npass\n```", 1, Page::H2);
    test("**unfinished\n[bad](x\n\n# 后文", 1, Page::H1);
    test("<div>\n\n## 后文", 0, Page::H2);
    test("#bad\n####### x\n\n**后文**", 2, Page::Bold);
    test("```c\n" + string(64, '\n') + "**后文**", 1, Page::Bold);
    test("```cpp\nbad\n\n## 后文\n\n~~~\nsecond\n\n# 下一章", 2, Page::H2);
    test("~~~js\nlet x = 1;\n**后文**", 1, Page::Bold);
    assert(check("x  \n```\n#bad\n```").empty());
    auto issues = check("ok\n\n```js\nbad");
    assert(issues.size() == 1 && issues[0].line == 3);
    // Table layout runs before Scintilla wraps paragraphs. A space used for
    // the inner padding must never become a separate styled fragment.
    const string tableSample =
        "| 步骤 |\n| --- |\n| 复制 `source pack`；`build.js` 生成；`input/*.json` + `make_assets.py` |\n";
    for (int width = 225; width <= 850; ++width) {
        Page p;
        p.width = width;
        p.inlineAdvance = 8.8125;
        assert(p.render(tableSample, {}));
        assert(p.rows.size() == 2);
        assert(p.text.size() == p.styles.size());
        vector<string> fragments;
        size_t pos = 0;
        while ((pos = p.styles.find(char(Page::Inline), pos)) != string::npos) {
            auto end = p.styles.find_first_not_of(char(Page::Inline), pos);
            fragments.push_back(p.text.substr(pos, end - pos));
            pos = end;
        }
        assert((fragments ==
                vector<string>{" source pack ", " build.js ", " input/*.json ", " make_assets.py "}));
        assert(p.text.find(" source pack ；") != string::npos);
    }
    cout << "PASS | table inline code and punctuation at 626 widths\n";
    string big;
    for (int i = 0; i < 100000; ++i)
        big += "## Chapter title\n\nSome **bold** and `code`, a [site](https://example.com) and some plain "
               "text.\n\n";
    auto t0 = Clock::now();
    vector<Repair> fixes;
    auto result = check(big, &fixes);
    auto t1 = Clock::now();
    Page p;
    assert(result.empty() && p.render(big, fixes));
    auto t2 = Clock::now();
    cout << "PASS | " << big.size() << " bytes | lint "
         << chrono::duration_cast<chrono::milliseconds>(t1 - t0).count() << " ms | parse and style "
         << chrono::duration_cast<chrono::milliseconds>(t2 - t1).count() << " ms\n";
}
