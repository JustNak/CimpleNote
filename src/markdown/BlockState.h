#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cimplenote {

// Packed highlighter state for QSyntaxHighlighter::setCurrentBlockState.
// toInt() is always a non-negative int32_t so Qt can store it directly.
// fromInt(-1) (Qt's "no previous state") maps to the document-start value 0.
//
// Zero-allocation 31-bit contract: scanLine and renderHtml share the same core
// grammar with exact parity for single lists, siblings, quotes, fences, tables,
// and standard 2-space nested lists. Because userState() is one 32-bit word
// (bit 31 always 0), this packs innermost contentIndent plus depth 0..15 rather
// than an ancestor indent stack. Multi-level heterogeneous ancestor list-indent
// stacks (e.g. ordered outer ci=3 + nested list + indent-2 ATX) are resolved
// exactly by full-document renderHtml.
//
// Bit layout of the 32-bit word (bit 31 is always 0):
//   [0..3]   kind            Kind (Document, Fence, IndentedCode, Table, Paragraph)
//   [4..11]  fenceLen/cols   opening fence run length, or table-header cell count
//                            0..255 (fence and table-candidate never overlap)
//   [12]     fenceTilde      0 = backtick fence, 1 = tilde fence
//   [13..17] indent          innermost list content indent 0..31, or (when
//                            listDepth==0) a document-level fence opening indent
//   [18..21] quoteDepth      open block-quote depth 0..15
//   [22..25] listDepth       open list depth 0..15
//   [26]     setextCand      previous leaf was a paragraph (next ---/=== is setext)
//   [27]     lastBlank       previous line was blank
//   [28]     listOrdered     innermost list is ordered
//   [29]     inTable         inside a GFM table after the delimiter row
//   [30]     tableCand       previous leaf was a GFM table header row
//   [31]     sign            0, so the packed int is never negative
class BlockState {
public:
    enum class Kind : std::uint8_t {
        Document = 0,
        Paragraph = 1,
        Fence = 2,
        IndentedCode = 3,
        Table = 4
    };

    static BlockState none() noexcept;
    static BlockState fromInt(std::int32_t packed) noexcept;
    std::int32_t toInt() const noexcept;

    Kind kind() const noexcept;
    void setKind(Kind k) noexcept;

    int fenceLength() const noexcept;
    char fenceChar() const noexcept;
    int fenceIndent() const noexcept;
    void setFence(char ch, int length, int indent) noexcept;
    void clearFence() noexcept;

    int quoteDepth() const noexcept;
    void setQuoteDepth(int depth) noexcept;

    int listDepth() const noexcept;
    void setListDepth(int depth) noexcept;

    int contentIndent() const noexcept;
    void setContentIndent(int indent) noexcept;

    bool setextCandidate() const noexcept;
    void setSetextCandidate(bool value) noexcept;

    bool lastBlank() const noexcept;
    void setLastBlank(bool value) noexcept;

    bool listOrdered() const noexcept;
    void setListOrdered(bool value) noexcept;

    bool inTable() const noexcept;
    void setInTable(bool value) noexcept;

    bool tableCandidate() const noexcept;
    void setTableCandidate(bool value) noexcept;

    int tableHeaderCols() const noexcept;
    void setTableHeaderCols(int cols) noexcept;

    bool operator==(const BlockState& other) const noexcept;
    bool operator!=(const BlockState& other) const noexcept;

private:
    std::uint32_t bits_ = 0;
};

struct FenceMatch {
    bool ok = false;
    bool closer = false;
    char ch = '`';
    int length = 0;
    int indent = 0;
    std::size_t fenceAt = 0;
    std::size_t fenceEnd = 0;
    std::string_view info{};
};

struct ListMatch {
    bool ok = false;
    bool ordered = false;
    bool task = false;
    bool checked = false;
    char bullet = '-';
    int markerIndent = 0;
    int markerWidth = 0;
    int contentIndent = 0;
    std::size_t markerAt = 0;
    std::size_t afterMarker = 0;
    std::size_t taskAt = 0;
    std::size_t afterTask = 0;
};

bool isThematicBreak(std::string_view line) noexcept;
bool isSetextUnderline(std::string_view line, int& level) noexcept;
int atxHeadingLevel(std::string_view line, std::size_t& contentAt, std::size_t& contentEnd) noexcept;
FenceMatch matchFence(std::string_view line, int maxIndent = 3) noexcept;
ListMatch matchList(std::string_view line, int minIndent) noexcept;
bool isTableDelimiterRow(std::string_view line) noexcept;
int countTableCells(std::string_view line) noexcept;
std::string_view trimAscii(std::string_view s) noexcept;
bool asciiPunctuation(char ch) noexcept;
bool asciiEscapable(char ch) noexcept;

inline bool mdIsSpace(char ch) noexcept
{
    return ch == ' ' || ch == '\t';
}

inline int countIndent(std::string_view line, std::size_t& index) noexcept
{
    int indent = 0;
    const std::size_t n = line.size();
    while (index < n) {
        const char ch = line[index];
        if (ch == ' ') {
            ++indent;
            ++index;
        } else if (ch == '\t') {
            indent += 4 - (indent % 4);
            ++index;
        } else {
            break;
        }
    }
    return indent;
}

inline bool lineIsBlank(std::string_view line) noexcept
{
    for (char ch : line) {
        if (!mdIsSpace(ch)) {
            return false;
        }
    }
    return true;
}

inline std::size_t consumeQuotes(std::string_view line, std::size_t index, int maxDepth, int& depth) noexcept
{
    depth = 0;
    const std::size_t n = line.size();
    while (depth < maxDepth && index < n) {
        std::size_t i = index;
        int indent = 0;
        const std::size_t nn = line.size();
        while (i < nn) {
            const char ch = line[i];
            if (ch == ' ') {
                ++indent;
                ++i;
            } else if (ch == '\t') {
                indent += 4 - (indent % 4);
                ++i;
            } else {
                break;
            }
        }
        if (indent > 3 || i >= n || line[i] != '>') {
            break;
        }
        ++i;
        if (i < n && line[i] == ' ') {
            ++i;
        }
        index = i;
        ++depth;
    }
    return index;
}

inline bool isFenceCloser(const FenceMatch& close, char openCh, int openLen) noexcept
{
    return close.ok && close.ch == openCh && close.length >= openLen && close.info.empty();
}

inline int fenceMatchMaxIndent(int listDepth, int contentIndent) noexcept
{
    if (listDepth <= 0) {
        return 3;
    }
    const int cap = contentIndent + 3;
    return cap > 3 ? cap : 3;
}

inline constexpr int kMaxTableCols = 255;

// ATX/fence at column 0, or indented less than the open list's content column,
// interrupt that list. Matches HtmlRenderer::closeListsBeyondIndent.
inline bool indentClosesList(int indent, int contentIndent) noexcept
{
    return indent <= 0 || indent < contentIndent;
}

inline char hrefAsciiLower(char c) noexcept
{
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

// Length of a scheme separator at k, or 0. Recognizes `:`, `%3A`, `%253A`,
// `&colon;`, `&#58` / `&#0*58;` (semicolon optional), and `&#x0*3a` / `&#X0*3A`.
inline std::size_t hrefSchemeSepLen(std::string_view dest, std::size_t k) noexcept
{
    const std::size_t n = dest.size();
    if (k >= n) {
        return 0;
    }
    if (dest[k] == ':') {
        return 1;
    }
    if (dest[k] == '%') {
        if (k + 4 < n && dest[k + 1] == '2' && dest[k + 2] == '5' && dest[k + 3] == '3'
            && (dest[k + 4] == 'a' || dest[k + 4] == 'A')) {
            return 5;
        }
        if (k + 2 < n && dest[k + 1] == '3' && (dest[k + 2] == 'a' || dest[k + 2] == 'A')) {
            return 3;
        }
        return 0;
    }
    if (dest[k] != '&') {
        return 0;
    }
    if (k + 7 <= n) {
        bool colonEnt = true;
        const char lit[] = "&colon;";
        for (std::size_t i = 0; i < 7; ++i) {
            if (hrefAsciiLower(dest[k + i]) != lit[i]) {
                colonEnt = false;
                break;
            }
        }
        if (colonEnt) {
            return 7;
        }
    }
    if (k + 1 >= n || dest[k + 1] != '#') {
        return 0;
    }
    std::size_t p = k + 2;
    if (p < n && (dest[p] == 'x' || dest[p] == 'X')) {
        ++p;
        while (p < n && dest[p] == '0') {
            ++p;
        }
        if (p < n && dest[p] == '3' && p + 1 < n && (dest[p + 1] == 'a' || dest[p + 1] == 'A')) {
            p += 2;
            if (p < n && dest[p] == ';') {
                ++p;
            }
            return p - k;
        }
        return 0;
    }
    while (p < n && dest[p] == '0') {
        ++p;
    }
    if (p < n && dest[p] == '5' && p + 1 < n && dest[p + 1] == '8'
        && (p + 2 >= n || dest[p + 2] < '0' || dest[p + 2] > '9')) {
        p += 2;
        if (p < n && dest[p] == ';') {
            ++p;
        }
        return p - k;
    }
    return 0;
}

inline bool hrefIsSafe(std::string_view dest) noexcept
{
    std::size_t i = 0;
    while (i < dest.size() && static_cast<unsigned char>(dest[i]) <= 0x20u) {
        ++i;
    }
    dest.remove_prefix(i);
    if (dest.empty() || dest[0] == '#') {
        return true;
    }
    if (dest.size() >= 7) {
        const char a = hrefAsciiLower(dest[0]);
        const char b = hrefAsciiLower(dest[1]);
        const char c = hrefAsciiLower(dest[2]);
        const char d = hrefAsciiLower(dest[3]);
        if (a == 'h' && b == 't' && c == 't' && d == 'p') {
            if (dest[4] == ':' && dest[5] == '/' && dest[6] == '/') {
                return true;
            }
            if (dest.size() >= 8 && hrefAsciiLower(dest[4]) == 's' && dest[5] == ':' && dest[6] == '/'
                && dest[7] == '/') {
                return true;
            }
        }
        if (a == 'm' && b == 'a' && c == 'i' && d == 'l' && hrefAsciiLower(dest[4]) == 't'
            && hrefAsciiLower(dest[5]) == 'o' && dest[6] == ':') {
            return true;
        }
    }
    std::size_t colon = dest.size();
    for (std::size_t k = 0; k < dest.size(); ++k) {
        const char ch = dest[k];
        if ((ch == ':' || ch == '%' || ch == '&') && hrefSchemeSepLen(dest, k) != 0) {
            colon = k;
            break;
        }
        if (ch == '/' || ch == '?') {
            return true;
        }
        if (ch == '#') {
            if (k > 0 && dest[k - 1] == '&') {
                continue;
            }
            return true;
        }
    }
    if (colon == dest.size()) {
        return true;
    }
    auto schemeIs = [&](const char* p, std::size_t n) noexcept {
        if (colon != n) {
            return false;
        }
        for (std::size_t k = 0; k < n; ++k) {
            if (hrefAsciiLower(dest[k]) != p[k]) {
                return false;
            }
        }
        return true;
    };
    return schemeIs("http", 4) || schemeIs("https", 5) || schemeIs("mailto", 6);
}

} // namespace cimplenote
