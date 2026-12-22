#pragma once
#include "line-wrap.h"
#include <cmath>

// Each wrapped line uses pixel tab stops. The preview remains searchable and selectable.
inline void Page::layoutTable() {
    if (table.empty() || table.front().empty())
        return;
    const unsigned begin = table.front().front().begin;
    string raw = text.substr(begin), fmt = styles.substr(begin);
    text.resize(begin);
    styles.resize(begin);
    for (char &c : raw)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    struct Slice {
        unsigned a, b;
        int width;
        int picture = -1;
    };
    const int pad = max(7, em * 2 / 3);
    int columns = table.front().size();
    // Very wide tables continue in a second band, preserving every cell.
    int perBand = max(1, width / max(54, em * 4));
    int bands = (columns + perBand - 1) / perBand;
    perBand = (columns + bands - 1) / bands;
    vector<int> weights(columns, 0);
    auto glyph = [&](unsigned &at) -> double {
        unsigned first = (unsigned char)raw[at++];
        unsigned cp = first;
        if (first >= 192) {
            cp &= first < 224 ? 31 : first < 240 ? 15 : 7;
            while (at < raw.size() && (raw[at] & 192) == 128)
                cp = (cp << 6) | (raw[at++] & 63);
        }
        if (fmt[at - 1] == Inline && cp < 128 && inlineAdvance > 0)
            return inlineAdvance;
        int w = measure ? measure(cp) : 0;
        if (!w)
            w = cp < 128 ? em * 3 / 5 : em;
        return max(w, int(fmt[at - 1] == Inline ? em * 3 / 5 : 0));
    };
    for (auto &line : table) {
        for (int i = 0; i < int(line.size()); ++i) {
            auto &c = line[i];
            c.begin -= begin;
            c.end -= begin;
            double w = 0;
            for (unsigned a = c.begin; a < c.end && w < width;)
                w += glyph(a);
            weights[i] = max(weights[i], min(int(ceil(w)), width) + 2 * pad);
            for (auto &pic : c.pictures)
                weights[i] = max(weights[i], min(pic->w, width / 2) + 2 * pad);
        }
    }
    vector<vector<int>> grids;
    for (int i = 0; i < columns; i += perBand) {
        int count = min(columns - i, perBand);
        int sum = 0;
        for (int j = 0; j < count; ++j)
            sum += weights[i + j];
        int minimum = min(width / count, em * 5);
        vector<int> grid{0};
        int done = 0;
        for (int j = 0; j < count; ++j) {
            done += weights[i + j];
            grid.push_back(minimum * (j + 1) + int(int64_t(width - minimum * count) * done / sum));
        }
        grids.push_back(move(grid));
    }
    vector<double> advances;
    for (size_t r = 0; r < table.size(); ++r) {
        if (rowSources[r] != UINT32_MAX)
            anchor(rowSources[r]);
        for (int band = 0; band < int(grids.size()); ++band) {
            const auto &edges = grids[band];
            int n = int(edges.size()) - 1;
            vector<vector<Slice>> parts(n);
            vector<Image> thumbnails;
            size_t height = 1;
            for (int i = 0; i < n; i++) {
                int col = band * perBand + i;
                if (col >= int(table[r].size()))
                    continue;
                auto &c = table[r][col];
                int room = edges[i + 1] - edges[i] - 2 * pad;
                const int size = int(c.end - c.begin);
                advances.resize(size + 1);
                advances[0] = 0;
                for (unsigned a = c.begin; a < c.end;) {
                    const double before = advances[a - c.begin];
                    const double step = glyph(a);
                    advances[a - c.begin] = before + step;
                }
                int start = 0;
                auto emit = [&](int end) {
                    int used = int(ceil(advances[end] - advances[start]));
                    parts[i].push_back({c.begin + start, c.begin + end, used});
                    start = end;
                };
                if (advances[size] > room)
                    LeafMark::wrap(raw.data() + c.begin, fmt.data() + c.begin, advances.data(), size, room,
                                   emit);
                if (size)
                    emit(size);
                for (auto &pic : c.pictures) {
                    auto img = fit(pic, room);
                    auto startLine = parts[i].size();
                    parts[i].resize(startLine + imageLines(img), Slice{0, 0, 0});
                    parts[i][startLine] = {0, 0, img.w, int(thumbnails.size())};
                    thumbnails.push_back(move(img));
                }
                height = max(height, parts[i].size());
            }
            Row row{unsigned(text.size()), 0, edges, {}};
            size_t firstImage = images.size();
            for (size_t k = 0; k < height; ++k) {
                vector<int> stops;
                for (int i = 0; i < n; i++) {
                    int x = edges[i] + pad;
                    put("\t", r ? Body : Header);
                    if (k < parts[i].size()) {
                        auto part = parts[i][k];
                        auto align = table[r][band * perBand + i].align;
                        int free = max(0, edges[i + 1] - edges[i] - 2 * pad - part.width);
                        if (align == MD_ALIGN_RIGHT)
                            x += free;
                        if (align == MD_ALIGN_CENTER)
                            x += free / 2;
                        if (part.picture >= 0) {
                            auto &img = thumbnails[part.picture];
                            img.begin = text.size() - 1;
                            img.x = x;
                            images.push_back(move(img));
                        }
                        text.append(raw, part.a, part.b - part.a);
                        styles.append(fmt, part.a, part.b - part.a);
                    }
                    stops.push_back(x);
                }
                put("\n", r ? Body : Header);
                row.stops.push_back(move(stops));
            }
            row.end = text.size();
            for (size_t k = firstImage; k < images.size(); ++k)
                images[k].end = row.end;
            rows.push_back(move(row));
        }
    }
    table.clear();
    rowSources.clear();
}
