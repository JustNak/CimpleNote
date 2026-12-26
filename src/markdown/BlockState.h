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
//   [4..9]   fenceLen        opening fence run length 0..63 (0 if not in a fence)
//   [10]     fenceTilde      0 = backtick fence, 1 = tilde fence
//   [11..15] indent          fence opening indent, or list-item content indent, 0..31
//   [16..19] quoteDepth      open block-quote depth 0..15
//   [20..23] listDepth       open list depth 0..15
//   [24]     setextCand      previous leaf was a paragraph (next ---/=== is setext)
//   [25]     lastBlank       previous line was blank
//   [26]     listOrdered     innermost list is ordered
//   [27]     inTable         inside a GFM table after the delimiter row
//   [28..30] reserved        0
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

int countIndent(std::string_view line, std::size_t& index) noexcept;
bool lineIsBlank(std::string_view line) noexcept;
bool isThematicBreak(std::string_view line) noexcept;
bool isSetextUnderline(std::string_view line, int& level) noexcept;
int atxHeadingLevel(std::string_view line, std::size_t& contentAt, std::size_t& contentEnd) noexcept;
FenceMatch matchFence(std::string_view line) noexcept;
ListMatch matchList(std::string_view line, int minIndent) noexcept;
bool isTableDelimiterRow(std::string_view line) noexcept;
std::size_t consumeQuotes(std::string_view line, std::size_t index, int maxDepth, int& depth) noexcept;
std::string_view trimAscii(std::string_view s) noexcept;
bool asciiPunctuation(char ch) noexcept;
bool asciiEscapable(char ch) noexcept;

} // namespace cimplenote
