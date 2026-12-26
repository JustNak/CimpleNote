#include "HtmlRenderer.h"
#include "BlockState.h"
#include "InlineScanner.h"

#include <cassert>
#include <cstddef>
#include <cstring>
#include <vector>

namespace cimplenote {
namespace {

struct Line {
    std::string_view text;
};

void splitLines(std::string_view doc, std::vector<Line>& lines)
{
    lines.clear();
    if (doc.empty()) {
        return;
    }
    lines.reserve((doc.size() / 20) + 8);
    const char* const base = doc.data();
    const std::size_t n = doc.size();
    std::size_t i = 0;
    while (i < n) {
        const std::size_t start = i;
        const char* hitN = static_cast<const char*>(std::memchr(base + i, '\n', n - i));
        const std::size_t toNl = hitN != nullptr ? static_cast<std::size_t>(hitN - (base + i)) : n - i;
        const char* hitR = static_cast<const char*>(std::memchr(base + i, '\r', toNl));
        if (hitR != nullptr) {
            i = static_cast<std::size_t>(hitR - base);
        } else if (hitN != nullptr) {
            i = static_cast<std::size_t>(hitN - base);
        } else {
            i = n;
        }
        Line ln;
        ln.text = std::string_view(base + start, i - start);
        lines.push_back(ln);
        if (i >= n) {
            break;
        }
        if (base[i] == '\r') {
            ++i;
            if (i < n && base[i] == '\n') {
                ++i;
            }
        } else {
            ++i;
        }
        if (i == n) {
            Line blank;
            blank.text = std::string_view{};
            lines.push_back(blank);
            break;
        }
    }
}

enum class CK : std::uint8_t { Quote, Ul, Ol, Item, Fence, Indent };

struct Frame {
    CK k = CK::Quote;
    int markerIndent = 0;
    int contentIndent = 0;
    char fenceCh = '`';
    int fenceLen = 0;
    int fenceIndent = 0;
    int quoteDepth = 0;
    bool para = false;
};

void closePara(std::string& out, std::vector<Frame>& st)
{
    for (auto it = st.rbegin(); it != st.rend(); ++it) {
        if (it->para) {
            out += "</p>\n";
            it->para = false;
            return;
        }
        if (it->k == CK::Fence || it->k == CK::Indent) {
            return;
        }
    }
}

bool anyPara(const std::vector<Frame>& st)
{
    for (const Frame& f : st) {
        if (f.para) {
            return true;
        }
    }
    return false;
}

void openPara(std::string& out, std::vector<Frame>& st)
{
    if (anyPara(st)) {
        return;
    }
    out += "<p>";
    if (st.empty()) {
        Frame f;
        f.k = CK::Quote;
        f.para = true;
        f.markerIndent = -1;
        st.push_back(f);
        return;
    }
    st.back().para = true;
}

void closeFence(std::string& out, std::vector<Frame>& st)
{
    if (!st.empty() && (st.back().k == CK::Fence || st.back().k == CK::Indent)) {
        out += "</code></pre>\n";
        st.pop_back();
    }
}

void closeQuote(std::string& out, std::vector<Frame>& st);
void closeItem(std::string& out, std::vector<Frame>& st);
void closeList(std::string& out, std::vector<Frame>& st);

void closeItem(std::string& out, std::vector<Frame>& st)
{
    closePara(out, st);
    closeFence(out, st);
    while (!st.empty() && st.back().k == CK::Quote) {
        const std::size_t n = st.size();
        closeQuote(out, st);
        if (st.size() >= n) {
            st.pop_back();
        }
    }
    closeFence(out, st);
    if (!st.empty() && st.back().k == CK::Item) {
        out += "</li>\n";
        st.pop_back();
    }
}

void closeList(std::string& out, std::vector<Frame>& st)
{
    closeItem(out, st);
    while (!st.empty() && st.back().k != CK::Ul && st.back().k != CK::Ol) {
        const std::size_t n = st.size();
        if (st.back().k == CK::Item) {
            closeItem(out, st);
        } else if (st.back().k == CK::Quote) {
            closeQuote(out, st);
        } else if (st.back().k == CK::Fence || st.back().k == CK::Indent) {
            closeFence(out, st);
        } else {
            st.pop_back();
        }
        if (st.size() >= n) {
            st.pop_back();
        }
    }
    if (!st.empty() && (st.back().k == CK::Ul || st.back().k == CK::Ol)) {
        out += st.back().k == CK::Ul ? "</ul>\n" : "</ol>\n";
        st.pop_back();
    }
}

void closeQuote(std::string& out, std::vector<Frame>& st)
{
    while (!st.empty() && st.back().k != CK::Quote) {
        const std::size_t n = st.size();
        if (st.back().k == CK::Item || st.back().k == CK::Ul || st.back().k == CK::Ol) {
            closeList(out, st);
        } else if (st.back().k == CK::Fence || st.back().k == CK::Indent) {
            closeFence(out, st);
        } else {
            closePara(out, st);
            st.pop_back();
        }
        if (st.size() >= n) {
            st.pop_back();
        }
    }
    closePara(out, st);
    if (!st.empty() && st.back().k == CK::Quote && st.back().markerIndent >= 0) {
        out += "</blockquote>\n";
        st.pop_back();
    } else if (!st.empty() && st.back().k == CK::Quote) {
        st.pop_back();
    }
}

void closeAll(std::string& out, std::vector<Frame>& st)
{
    while (!st.empty()) {
        switch (st.back().k) {
        case CK::Fence:
        case CK::Indent:
            closeFence(out, st);
            break;
        case CK::Item:
            closeItem(out, st);
            break;
        case CK::Ul:
        case CK::Ol:
            closeList(out, st);
            break;
        case CK::Quote:
            closeQuote(out, st);
            break;
        }
    }
}

int quoteCount(const std::vector<Frame>& st)
{
    int n = 0;
    for (const Frame& f : st) {
        if (f.k == CK::Quote && f.markerIndent >= 0) {
            ++n;
        }
    }
    return n;
}

std::string_view peekSameQuoteRest(std::string_view next, int quotes) noexcept
{
    int nextQuotes = 0;
    const std::size_t idx = consumeQuotes(next, 0, 15, nextQuotes);
    if (nextQuotes != quotes) {
        return {};
    }
    return next.substr(idx);
}

void syncQuotes(std::string& out, std::vector<Frame>& st, int depth)
{
    int have = quoteCount(st);
    while (have > depth) {
        const std::size_t n = st.size();
        closeQuote(out, st);
        have = quoteCount(st);
        if (st.size() >= n) {
            break;
        }
    }
    while (have < depth) {
        closePara(out, st);
        if (!st.empty() && st.back().k == CK::Item) {
            out += '\n';
        }
        out += "<blockquote>\n";
        Frame f;
        f.k = CK::Quote;
        f.markerIndent = 0;
        st.push_back(f);
        ++have;
    }
}

int innermostQuoteIndex(const std::vector<Frame>& st) noexcept
{
    for (int i = static_cast<int>(st.size()) - 1; i >= 0; --i) {
        const Frame& f = st[static_cast<std::size_t>(i)];
        if (f.k == CK::Quote && f.markerIndent >= 0) {
            return i;
        }
    }
    return -1;
}

int listDepth(const std::vector<Frame>& st)
{
    int n = 0;
    const int from = innermostQuoteIndex(st);
    for (int i = from + 1; i < static_cast<int>(st.size()); ++i) {
        const CK k = st[static_cast<std::size_t>(i)].k;
        if (k == CK::Ul || k == CK::Ol) {
            ++n;
        }
    }
    return n;
}

void closeListsTo(std::string& out, std::vector<Frame>& st, int depth)
{
    while (listDepth(st) > depth) {
        const std::size_t n = st.size();
        closeList(out, st);
        if (st.size() >= n) {
            assert(st.size() < n);
            if (st.empty()) {
                break;
            }
            st.pop_back();
        }
    }
}

const Frame* innermostList(const std::vector<Frame>& st) noexcept
{
    for (auto it = st.rbegin(); it != st.rend(); ++it) {
        if (it->k == CK::Quote && it->markerIndent >= 0) {
            break;
        }
        if (it->k == CK::Ul || it->k == CK::Ol) {
            return &(*it);
        }
    }
    return nullptr;
}

void closeListsBeyondIndent(std::string& out, std::vector<Frame>& st, int indent)
{
    if (indent <= 0) {
        closeListsTo(out, st, 0);
        return;
    }
    while (listDepth(st) > 0) {
        const Frame* inn = innermostList(st);
        if (inn == nullptr || !indentClosesList(indent, inn->contentIndent)) {
            break;
        }
        const std::size_t n = st.size();
        closeList(out, st);
        if (st.size() >= n) {
            assert(st.size() < n);
            if (st.empty()) {
                break;
            }
            st.pop_back();
        }
    }
}

void splitCells(std::string_view line, std::vector<std::string_view>& cells)
{
    cells.clear();
    std::string_view s = trimAscii(line);
    if (s.empty()) {
        return;
    }
    std::size_t i = 0;
    if (s[0] == '|') {
        ++i;
    }
    std::size_t start = i;
    for (; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            ++i;
            continue;
        }
        if (s[i] == '|') {
            cells.push_back(trimAscii(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    if (start < s.size()) {
        const std::string_view last = trimAscii(s.substr(start));
        if (!last.empty() || s.back() != '|') {
            cells.push_back(last);
        }
    }
}

void emitRow(std::string& out, const std::vector<std::string_view>& cells, bool header)
{
    out += "<tr>\n";
    const char* open = header ? "<th>" : "<td>";
    const char* close = header ? "</th>\n" : "</td>\n";
    for (std::string_view c : cells) {
        out += open;
        InlineScanner::appendHtml(out, c);
        out += close;
    }
    out += "</tr>\n";
}

std::string_view firstWord(std::string_view info) noexcept
{
    std::size_t i = 0;
    while (i < info.size() && (info[i] == ' ' || info[i] == '\t')) {
        ++i;
    }
    std::size_t j = i;
    while (j < info.size() && info[j] != ' ' && info[j] != '\t') {
        ++j;
    }
    return info.substr(i, j - i);
}

int stripFenceIndent(std::string_view line, int fenceIndent) noexcept
{
    int stripped = 0;
    std::size_t i = 0;
    while (i < line.size() && stripped < fenceIndent) {
        if (line[i] == ' ') {
            ++stripped;
            ++i;
        } else if (line[i] == '\t') {
            const int add = 4 - (stripped % 4);
            if (stripped + add > fenceIndent) {
                break;
            }
            stripped += add;
            ++i;
        } else {
            break;
        }
    }
    return static_cast<int>(i);
}

} // namespace

std::string HtmlRenderer::render(std::string_view doc)
{
    thread_local std::vector<Line> lines;
    splitLines(doc, lines);
    std::string out;
    out.reserve(doc.size() * 2 + 256);
    thread_local std::vector<Frame> st;
    st.clear();
    st.reserve(16);
    bool tableOpen = false;
    bool tableHead = false;
    thread_local std::vector<std::string_view> cells;
    cells.clear();
    if (cells.capacity() < 8) {
        cells.reserve(8);
    }

    auto finishTable = [&]() {
        if (tableOpen) {
            if (!tableHead) {
                out += "</tbody>\n";
            } else {
                out += "</thead>\n";
            }
            out += "</table>\n";
            tableOpen = false;
            tableHead = false;
        }
    };

    const int nlines = static_cast<int>(lines.size());
    for (int li = 0; li < nlines; ++li) {
        const std::string_view line = lines[static_cast<std::size_t>(li)].text;
        const std::string_view next = (li + 1 < nlines) ? lines[static_cast<std::size_t>(li + 1)].text : std::string_view{};

        if (!st.empty() && st.back().k == CK::Fence) {
            const Frame f = st.back();
            int qdepth = 0;
            std::size_t idx = consumeQuotes(line, 0, f.quoteDepth, qdepth);
            std::string_view rest = line.substr(idx);
            const int closeMax = f.contentIndent + 3 > 3 ? f.contentIndent + 3 : 3;
            const FenceMatch close = matchFence(rest, closeMax);
            if (isFenceCloser(close, f.fenceCh, f.fenceLen)) {
                closeFence(out, st);
                continue;
            }
            const int skip = stripFenceIndent(rest, f.fenceIndent);
            InlineScanner::appendEscaped(out, rest.substr(static_cast<std::size_t>(skip)));
            out += '\n';
            continue;
        }

        if (!st.empty() && st.back().k == CK::Indent) {
            std::size_t idx = 0;
            const int indent = countIndent(line, idx);
            if (lineIsBlank(line)) {
                out += '\n';
                continue;
            }
            if (indent >= 4) {
                std::size_t s = 0;
                int col = 0;
                while (s < line.size() && col < 4) {
                    if (line[s] == ' ') {
                        ++col;
                        ++s;
                    } else if (line[s] == '\t') {
                        col += 4 - (col % 4);
                        ++s;
                    } else {
                        break;
                    }
                }
                InlineScanner::appendEscaped(out, line.substr(s));
                out += '\n';
                continue;
            }
            closeFence(out, st);
        }

        if (line.empty()) {
            closePara(out, st);
            finishTable();
            syncQuotes(out, st, 0);
            closeListsTo(out, st, 0);
            continue;
        }

        int qdepth = 0;
        std::size_t idx = consumeQuotes(line, 0, 15, qdepth);
        std::string_view rest = line.substr(idx);
        std::size_t restI = 0;
        const int indent = countIndent(rest, restI);

        if (quoteCount(st) != qdepth) {
            finishTable();
        }
        syncQuotes(out, st, qdepth);

        if (lineIsBlank(rest) || rest.empty()) {
            closePara(out, st);
            if (!st.empty() && st.back().k == CK::Indent) {
                out += '\n';
            }
            closeListsTo(out, st, 0);
            finishTable();
            continue;
        }

        const std::string_view nextRest = peekSameQuoteRest(next, qdepth);

        const char lead = restI < rest.size() ? rest[restI] : '\0';
        const bool maybeLeaf = lead == '#' || lead == '`' || lead == '~' || lead == '-' || lead == '*'
            || lead == '_' || lead == '+' || lead == '|' || (lead >= '0' && lead <= '9') || indent >= 4
            || tableOpen;

        if (tableOpen) {
            if (isTableDelimiterRow(rest) && tableHead) {
                out += "</thead>\n<tbody>\n";
                tableHead = false;
                continue;
            }
            if (rest.find('|') != std::string_view::npos) {
                splitCells(rest, cells);
                emitRow(out, cells, false);
                continue;
            }
            finishTable();
        }

        if (!maybeLeaf) {
            int setextLevel = 0;
            if (isSetextUnderline(nextRest, setextLevel) && indent < 4 && !lineIsBlank(rest)
                && !matchList(rest, 0).ok) {
                closePara(out, st);
                finishTable();
                out += "<h";
                out += static_cast<char>('0' + setextLevel);
                out += '>';
                InlineScanner::appendHtml(out, rest);
                out += "</h";
                out += static_cast<char>('0' + setextLevel);
                out += ">\n";
                ++li;
                continue;
            }
            if (std::memchr(rest.data(), '|', rest.size()) != nullptr && isTableDelimiterRow(nextRest)) {
                const int headerCells = countTableCells(rest);
                if (headerCells >= 1 && headerCells <= kMaxTableCols
                    && headerCells == countTableCells(nextRest)) {
                    closePara(out, st);
                    finishTable();
                    closeListsTo(out, st, 0);
                    splitCells(rest, cells);
                    out += "<table>\n<thead>\n";
                    emitRow(out, cells, true);
                    tableOpen = true;
                    tableHead = true;
                    continue;
                }
            }
            finishTable();
            if (!anyPara(st)) {
                openPara(out, st);
                InlineScanner::appendHtml(out, rest);
            } else {
                out += '\n';
                InlineScanner::appendHtml(out, rest);
            }
            continue;
        }

        int listContentIndent = 0;
        if (const Frame* inn = innermostList(st)) {
            listContentIndent = inn->contentIndent;
        }
        const FenceMatch fence = matchFence(rest, fenceMatchMaxIndent(listDepth(st), listContentIndent));
        if (fence.ok && !fence.info.empty()) {
            closePara(out, st);
            finishTable();
            closeListsBeyondIndent(out, st, indent);
            if (!st.empty() && st.back().k == CK::Item) {
                out += '\n';
            }
            out += "<pre><code";
            const std::string_view lang = firstWord(fence.info);
            if (!lang.empty()) {
                out += " class=\"language-";
                InlineScanner::appendEscaped(out, lang);
                out += '"';
            }
            out += '>';
            Frame f;
            f.k = CK::Fence;
            f.fenceCh = fence.ch;
            f.fenceLen = fence.length > 255 ? 255 : fence.length;
            f.fenceIndent = fence.indent;
            if (const Frame* inn = innermostList(st)) {
                f.contentIndent = inn->contentIndent;
            }
            f.quoteDepth = qdepth;
            st.push_back(f);
            continue;
        }
        if (fence.ok && fence.info.empty()) {
            // Opener with no info, or a closer that leaked. Treat as opener.
            closePara(out, st);
            finishTable();
            closeListsBeyondIndent(out, st, indent);
            if (!st.empty() && st.back().k == CK::Item) {
                out += '\n';
            }
            out += "<pre><code>";
            Frame f;
            f.k = CK::Fence;
            f.fenceCh = fence.ch;
            f.fenceLen = fence.length > 255 ? 255 : fence.length;
            f.fenceIndent = fence.indent;
            if (const Frame* inn = innermostList(st)) {
                f.contentIndent = inn->contentIndent;
            }
            f.quoteDepth = qdepth;
            st.push_back(f);
            continue;
        }

        std::size_t atxAt = 0;
        std::size_t atxEnd = 0;
        const int atx = atxHeadingLevel(rest, atxAt, atxEnd);
        if (atx > 0) {
            closePara(out, st);
            finishTable();
            closeListsBeyondIndent(out, st, indent);
            if (!st.empty() && st.back().k == CK::Item) {
                out += '\n';
            }
            out += "<h";
            out += static_cast<char>('0' + atx);
            out += '>';
            InlineScanner::appendHtml(out, rest.substr(atxAt, atxEnd - atxAt));
            out += "</h";
            out += static_cast<char>('0' + atx);
            out += ">\n";
            continue;
        }

        const bool maybeList = lead == '-' || lead == '*' || lead == '+'
            || (lead >= '0' && lead <= '9');
        const ListMatch list = maybeList ? matchList(rest, 0) : ListMatch{};
        const bool listOk = list.ok && (indent < 4 || listDepth(st) > 0);

        int setextLevel = 0;
        if (!listOk && isSetextUnderline(nextRest, setextLevel) && indent < 4 && !lineIsBlank(rest)) {
            closePara(out, st);
            finishTable();
            out += "<h";
            out += static_cast<char>('0' + setextLevel);
            out += '>';
            InlineScanner::appendHtml(out, rest);
            out += "</h";
            out += static_cast<char>('0' + setextLevel);
            out += ">\n";
            ++li;
            continue;
        }

        if (isThematicBreak(rest)) {
            closePara(out, st);
            finishTable();
            closeListsTo(out, st, 0);
            out += "<hr>\n";
            continue;
        }

        if (listOk) {
            finishTable();
            closePara(out, st);
            const int quoteAt = innermostQuoteIndex(st);
            int newDepth = 1;
            for (int i = quoteAt + 1; i < static_cast<int>(st.size()); ++i) {
                const Frame& f = st[static_cast<std::size_t>(i)];
                if ((f.k == CK::Ul || f.k == CK::Ol) && list.markerIndent >= f.contentIndent) {
                    ++newDepth;
                }
            }
            while (listDepth(st) > newDepth) {
                closeList(out, st);
            }
            if (listDepth(st) == newDepth && !st.empty()) {
                // Same level: close previous item, maybe switch list type.
                Frame* innermost = nullptr;
                for (auto it = st.rbegin(); it != st.rend(); ++it) {
                    if (it->k == CK::Quote && it->markerIndent >= 0) {
                        break;
                    }
                    if (it->k == CK::Ul || it->k == CK::Ol) {
                        innermost = &(*it);
                        break;
                    }
                }
                const CK want = list.ordered ? CK::Ol : CK::Ul;
                if (innermost != nullptr && innermost->k != want) {
                    closeList(out, st);
                } else {
                    closeItem(out, st);
                }
            }
            if (listDepth(st) < newDepth) {
                closePara(out, st);
                if (!st.empty() && st.back().k == CK::Item) {
                    out += '\n';
                }
                out += list.ordered ? "<ol>\n" : "<ul>\n";
                Frame lf;
                lf.k = list.ordered ? CK::Ol : CK::Ul;
                lf.markerIndent = list.markerIndent;
                lf.contentIndent = list.contentIndent;
                st.push_back(lf);
            }
            out += "<li>";
            Frame item;
            item.k = CK::Item;
            item.markerIndent = list.markerIndent;
            item.contentIndent = list.contentIndent;
            st.push_back(item);
            std::string_view itemBody = rest.substr(list.afterTask);
            itemBody = trimAscii(itemBody);
            if (list.task) {
                out += "<input type=\"checkbox\" disabled";
                if (list.checked) {
                    out += " checked";
                }
                out += '>';
                if (!itemBody.empty()) {
                    out += ' ';
                }
            }
            if (!itemBody.empty()) {
                InlineScanner::appendHtml(out, itemBody);
            }
            continue;
        }

        if (indent >= 4 && !anyPara(st) && listDepth(st) == 0) {
            closePara(out, st);
            finishTable();
            out += "<pre><code>";
            std::size_t s = 0;
            int col = 0;
            while (s < rest.size() && col < 4) {
                if (rest[s] == ' ') {
                    ++col;
                    ++s;
                } else if (rest[s] == '\t') {
                    col += 4 - (col % 4);
                    ++s;
                } else {
                    break;
                }
            }
            InlineScanner::appendEscaped(out, rest.substr(s));
            out += '\n';
            Frame f;
            f.k = CK::Indent;
            st.push_back(f);
            continue;
        }

        if (rest.find('|') != std::string_view::npos && isTableDelimiterRow(nextRest)) {
            const int headerCells = countTableCells(rest);
            if (headerCells >= 1 && headerCells <= kMaxTableCols
                && headerCells == countTableCells(nextRest)) {
                closePara(out, st);
                finishTable();
                closeListsTo(out, st, 0);
                splitCells(rest, cells);
                out += "<table>\n<thead>\n";
                emitRow(out, cells, true);
                tableOpen = true;
                tableHead = true;
                continue;
            }
        }

        // Paragraph or lazy continuation.
        finishTable();
        if (!anyPara(st)) {
            openPara(out, st);
            InlineScanner::appendHtml(out, rest);
        } else {
            out += '\n';
            InlineScanner::appendHtml(out, rest);
        }
    }

    finishTable();
    closeAll(out, st);
    return out;
}

} // namespace cimplenote
