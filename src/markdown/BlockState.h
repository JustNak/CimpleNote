#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cimplenote {

// Packed highlighter state for QSyntaxHighlighter::setCurrentBlockState.
// toInt() is always a non-negative int32_t so Qt can store it directly.
// fromInt(-1) (Qt's "no previous state") maps to the document-start value 0.
//
// Bit layout of the 32-bit word (bit 31 is always 0):
//   [0..3]   kind            Kind (Document, Fence, IndentedCode, Table, Paragraph)
//   [4..11]  fenceLen/cols   opening fence run length, or table-header cell count
//                            0..255 (fence and table-candidate never overlap)
//   [12]     fenceTilde      0 = backtick fence, 1 = tilde fence
//   [13..17] indent          fence opening indent, or list-item content indent, 0..31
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
FenceMatch matchFence(std::string_view line) noexcept;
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
    std::size_t colon = dest.size();
    for (std::size_t k = 0; k < dest.size(); ++k) {
        const char ch = dest[k];
        if (ch == ':') {
            colon = k;
            break;
        }
        if (ch == '%' && k + 2 < dest.size() && dest[k + 1] == '3'
            && (dest[k + 2] == 'a' || dest[k + 2] == 'A')) {
            colon = k;
            break;
        }
        if (ch == '/' || ch == '?' || ch == '#') {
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
            char a = dest[k];
            if (a >= 'A' && a <= 'Z') {
                a = static_cast<char>(a - 'A' + 'a');
            }
            if (a != p[k]) {
                return false;
            }
        }
        return true;
    };
    return schemeIs("http", 4) || schemeIs("https", 5) || schemeIs("mailto", 6);
}

} // namespace cimplenote
