#include "BlockState.h"

namespace cimplenote {
namespace {

constexpr std::uint32_t kKindMask = 0xfu;
constexpr int kKindShift = 0;
constexpr std::uint32_t kFenceLenMask = 0xffu;
constexpr int kFenceLenShift = 4;
constexpr std::uint32_t kFenceTildeBit = 1u << 12;
constexpr std::uint32_t kIndentMask = 0x1fu;
constexpr int kIndentShift = 13;
constexpr std::uint32_t kQuoteMask = 0xfu;
constexpr int kQuoteShift = 18;
constexpr std::uint32_t kListMask = 0xfu;
constexpr int kListShift = 22;
constexpr std::uint32_t kSetextBit = 1u << 26;
constexpr std::uint32_t kBlankBit = 1u << 27;
constexpr std::uint32_t kOrderedBit = 1u << 28;
constexpr std::uint32_t kTableBit = 1u << 29;
constexpr std::uint32_t kTableCandBit = 1u << 30;
constexpr std::uint32_t kPositiveMask = 0x7fffffffu;

int clampU(int value, int lo, int hi) noexcept
{
    if (value < lo) {
        return lo;
    }
    if (value > hi) {
        return hi;
    }
    return value;
}

int field(std::uint32_t bits, std::uint32_t mask, int shift) noexcept
{
    return static_cast<int>((bits >> shift) & mask);
}

void setField(std::uint32_t& bits, std::uint32_t mask, int shift, int value) noexcept
{
    bits &= ~(mask << shift);
    bits |= (static_cast<std::uint32_t>(value) & mask) << shift;
}

bool isSpace(char ch) noexcept
{
    return ch == ' ' || ch == '\t';
}

} // namespace

BlockState BlockState::none() noexcept
{
    return BlockState{};
}

BlockState BlockState::fromInt(std::int32_t packed) noexcept
{
    BlockState s;
    if (packed < 0) {
        return s;
    }
    s.bits_ = static_cast<std::uint32_t>(packed) & kPositiveMask;
    return s;
}

std::int32_t BlockState::toInt() const noexcept
{
    return static_cast<std::int32_t>(bits_ & kPositiveMask);
}

BlockState::Kind BlockState::kind() const noexcept
{
    return static_cast<Kind>(field(bits_, kKindMask, kKindShift));
}

void BlockState::setKind(Kind k) noexcept
{
    setField(bits_, kKindMask, kKindShift, static_cast<int>(k));
}

int BlockState::fenceLength() const noexcept
{
    return field(bits_, kFenceLenMask, kFenceLenShift);
}

char BlockState::fenceChar() const noexcept
{
    return (bits_ & kFenceTildeBit) != 0 ? '~' : '`';
}

int BlockState::fenceIndent() const noexcept
{
    return contentIndent();
}

void BlockState::setFence(char ch, int length, int indent) noexcept
{
    setKind(Kind::Fence);
    setField(bits_, kFenceLenMask, kFenceLenShift, clampU(length, 0, 255));
    if (ch == '~') {
        bits_ |= kFenceTildeBit;
    } else {
        bits_ &= ~kFenceTildeBit;
    }
    // Bits 13-17 hold innermost list contentIndent while a list is open.
    // scanLine does not strip fence-body indent; HtmlRenderer stores fence
    // indent on its own stack. Only a document-level fence (listDepth==0)
    // stores the opener column here, for closer matching.
    if (listDepth() == 0) {
        setContentIndent(indent);
    }
    setSetextCandidate(false);
    setInTable(false);
}

void BlockState::clearFence() noexcept
{
    if (kind() == Kind::Fence) {
        setKind(Kind::Document);
    }
    setField(bits_, kFenceLenMask, kFenceLenShift, 0);
    bits_ &= ~kFenceTildeBit;
}

int BlockState::quoteDepth() const noexcept
{
    return field(bits_, kQuoteMask, kQuoteShift);
}

void BlockState::setQuoteDepth(int depth) noexcept
{
    setField(bits_, kQuoteMask, kQuoteShift, clampU(depth, 0, 15));
}

int BlockState::listDepth() const noexcept
{
    return field(bits_, kListMask, kListShift);
}

void BlockState::setListDepth(int depth) noexcept
{
    setField(bits_, kListMask, kListShift, clampU(depth, 0, 15));
}

int BlockState::contentIndent() const noexcept
{
    return field(bits_, kIndentMask, kIndentShift);
}

void BlockState::setContentIndent(int indent) noexcept
{
    setField(bits_, kIndentMask, kIndentShift, clampU(indent, 0, 31));
}

bool BlockState::setextCandidate() const noexcept
{
    return (bits_ & kSetextBit) != 0;
}

void BlockState::setSetextCandidate(bool value) noexcept
{
    if (value) {
        bits_ |= kSetextBit;
    } else {
        bits_ &= ~kSetextBit;
    }
}

bool BlockState::lastBlank() const noexcept
{
    return (bits_ & kBlankBit) != 0;
}

void BlockState::setLastBlank(bool value) noexcept
{
    if (value) {
        bits_ |= kBlankBit;
    } else {
        bits_ &= ~kBlankBit;
    }
}

bool BlockState::listOrdered() const noexcept
{
    return (bits_ & kOrderedBit) != 0;
}

void BlockState::setListOrdered(bool value) noexcept
{
    if (value) {
        bits_ |= kOrderedBit;
    } else {
        bits_ &= ~kOrderedBit;
    }
}

bool BlockState::inTable() const noexcept
{
    return (bits_ & kTableBit) != 0;
}

void BlockState::setInTable(bool value) noexcept
{
    if (value) {
        bits_ |= kTableBit;
        setKind(Kind::Table);
        bits_ &= ~kTableCandBit;
    } else {
        bits_ &= ~kTableBit;
        if (kind() == Kind::Table) {
            setKind(Kind::Document);
        }
    }
}

bool BlockState::tableCandidate() const noexcept
{
    return (bits_ & kTableCandBit) != 0;
}

void BlockState::setTableCandidate(bool value) noexcept
{
    if (value) {
        bits_ |= kTableCandBit;
    } else {
        bits_ &= ~kTableCandBit;
    }
}

int BlockState::tableHeaderCols() const noexcept
{
    return fenceLength();
}

void BlockState::setTableHeaderCols(int cols) noexcept
{
    setField(bits_, kFenceLenMask, kFenceLenShift, clampU(cols, 0, kMaxTableCols));
}

bool BlockState::operator==(const BlockState& other) const noexcept
{
    return bits_ == other.bits_;
}

bool BlockState::operator!=(const BlockState& other) const noexcept
{
    return bits_ != other.bits_;
}

bool isThematicBreak(std::string_view line) noexcept
{
    std::size_t i = 0;
    const int indent = countIndent(line, i);
    if (indent > 3 || i >= line.size()) {
        return false;
    }
    const char mark = line[i];
    if (mark != '-' && mark != '*' && mark != '_') {
        return false;
    }
    int count = 0;
    for (; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == mark) {
            ++count;
        } else if (!isSpace(ch)) {
            return false;
        }
    }
    return count >= 3;
}

bool isSetextUnderline(std::string_view line, int& level) noexcept
{
    std::size_t i = 0;
    const int indent = countIndent(line, i);
    if (indent > 3 || i >= line.size()) {
        return false;
    }
    const char mark = line[i];
    if (mark != '=' && mark != '-') {
        return false;
    }
    std::size_t j = i;
    while (j < line.size() && line[j] == mark) {
        ++j;
    }
    if (j == i) {
        return false;
    }
    while (j < line.size() && isSpace(line[j])) {
        ++j;
    }
    if (j != line.size()) {
        return false;
    }
    // A line of only dashes with 3+ marks is a thematic break, not setext,
    // unless the caller already decided the previous line was a paragraph.
    level = mark == '=' ? 1 : 2;
    return true;
}

int atxHeadingLevel(std::string_view line, std::size_t& contentAt, std::size_t& contentEnd) noexcept
{
    std::size_t i = 0;
    const int indent = countIndent(line, i);
    if (indent > 3 || i >= line.size() || line[i] != '#') {
        return 0;
    }
    std::size_t hashes = 0;
    while (i < line.size() && line[i] == '#' && hashes < 7) {
        ++i;
        ++hashes;
    }
    if (hashes < 1 || hashes > 6) {
        return 0;
    }
    if (i < line.size() && !isSpace(line[i])) {
        return 0;
    }
    while (i < line.size() && isSpace(line[i])) {
        ++i;
    }
    std::size_t end = line.size();
    while (end > i && isSpace(line[end - 1])) {
        --end;
    }
    std::size_t close = end;
    while (close > i && line[close - 1] == '#') {
        --close;
    }
    if (close < end && close > i && isSpace(line[close - 1])) {
        end = close;
        while (end > i && isSpace(line[end - 1])) {
            --end;
        }
    }
    contentAt = i;
    contentEnd = end;
    return static_cast<int>(hashes);
}

FenceMatch matchFence(std::string_view line, int maxIndent) noexcept
{
    FenceMatch m;
    std::size_t i = 0;
    const int indent = countIndent(line, i);
    if (maxIndent < 3) {
        maxIndent = 3;
    }
    if (indent > maxIndent || i >= line.size()) {
        return m;
    }
    const char ch = line[i];
    if (ch != '`' && ch != '~') {
        return m;
    }
    const std::size_t fenceAt = i;
    int length = 0;
    while (i < line.size() && line[i] == ch) {
        ++i;
        ++length;
    }
    if (length < 3) {
        return m;
    }
    if (ch == '`') {
        for (std::size_t k = i; k < line.size(); ++k) {
            if (line[k] == '`') {
                return m;
            }
        }
    }
    while (i < line.size() && isSpace(line[i])) {
        ++i;
    }
    std::size_t infoEnd = line.size();
    while (infoEnd > i && isSpace(line[infoEnd - 1])) {
        --infoEnd;
    }
    m.ok = true;
    m.ch = ch;
    m.length = length;
    m.indent = indent;
    m.fenceAt = fenceAt;
    m.fenceEnd = fenceAt + static_cast<std::size_t>(length);
    m.info = line.substr(i, infoEnd - i);
    m.closer = m.info.empty();
    return m;
}

ListMatch matchList(std::string_view line, int minIndent) noexcept
{
    ListMatch m;
    std::size_t i = 0;
    const int indent = countIndent(line, i);
    if (indent < minIndent || i >= line.size()) {
        return m;
    }
    // A thematic break of '*' or '-' is not a list.
    if (isThematicBreak(line)) {
        return m;
    }
    const std::size_t markerAt = i;
    bool ordered = false;
    char bullet = '-';
    int markerWidth = 0;
    if (line[i] == '-' || line[i] == '+' || line[i] == '*') {
        bullet = line[i];
        markerWidth = 1;
        ++i;
    } else if (line[i] >= '0' && line[i] <= '9') {
        std::size_t digits = 0;
        while (i < line.size() && line[i] >= '0' && line[i] <= '9' && digits < 9) {
            ++i;
            ++digits;
        }
        if (digits == 0 || i >= line.size() || (line[i] != '.' && line[i] != ')')) {
            return m;
        }
        ++i;
        markerWidth = static_cast<int>(i - markerAt);
        ordered = true;
        bullet = '1';
    } else {
        return m;
    }
    if (i >= line.size()) {
        // Marker at EOL is a list item with empty content.
    } else if (line[i] != ' ' && line[i] != '\t') {
        return m;
    } else {
        ++i;
    }
    int contentIndent = indent + markerWidth + 1;
    std::size_t afterMarker = i;
    while (i < line.size() && isSpace(line[i])) {
        ++i;
        ++contentIndent;
        if (contentIndent - (indent + markerWidth) > 4) {
            break;
        }
    }
    m.ok = true;
    m.ordered = ordered;
    m.bullet = bullet;
    m.markerIndent = indent;
    m.markerWidth = markerWidth;
    m.contentIndent = contentIndent;
    m.markerAt = markerAt;
    m.afterMarker = afterMarker;
    m.afterTask = afterMarker;
    if (i + 2 < line.size() && line[i] == '[') {
        const char box = line[i + 1];
        if ((box == ' ' || box == 'x' || box == 'X') && line[i + 2] == ']') {
            const std::size_t after = i + 3;
            if (after == line.size() || isSpace(line[after])) {
                m.task = true;
                m.checked = box == 'x' || box == 'X';
                m.taskAt = i;
                m.afterTask = after < line.size() && isSpace(line[after]) ? after + 1 : after;
            }
        }
    }
    return m;
}

bool isTableDelimiterRow(std::string_view line) noexcept
{
    std::size_t i = 0;
    countIndent(line, i);
    if (i < line.size() && line[i] == '|') {
        ++i;
    }
    int cells = 0;
    bool inCell = false;
    bool sawDash = false;
    bool sawPipe = false;
    for (; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '|') {
            if (!sawDash) {
                return false;
            }
            ++cells;
            inCell = false;
            sawDash = false;
            sawPipe = true;
            continue;
        }
        if (isSpace(ch)) {
            continue;
        }
        if (ch == '-' || ch == ':') {
            inCell = true;
            if (ch == '-') {
                sawDash = true;
            }
            continue;
        }
        return false;
    }
    if (inCell) {
        if (!sawDash) {
            return false;
        }
        ++cells;
    }
    return cells >= 1 && (sawPipe || cells >= 2);
}

int countTableCells(std::string_view line) noexcept
{
    const std::string_view s = trimAscii(line);
    if (s.empty()) {
        return 0;
    }
    std::size_t i = 0;
    if (s[0] == '|') {
        ++i;
    }
    int cells = 0;
    std::size_t start = i;
    for (; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            ++i;
            continue;
        }
        if (s[i] == '|') {
            ++cells;
            start = i + 1;
        }
    }
    if (start < s.size()) {
        const std::string_view last = trimAscii(s.substr(start));
        if (!last.empty() || s.back() != '|') {
            ++cells;
        }
    }
    return cells;
}

std::string_view trimAscii(std::string_view s) noexcept
{
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && isSpace(s[a])) {
        ++a;
    }
    while (b > a && isSpace(s[b - 1])) {
        --b;
    }
    return s.substr(a, b - a);
}

bool asciiPunctuation(char ch) noexcept
{
    switch (ch) {
    case '!':
    case '"':
    case '#':
    case '$':
    case '%':
    case '&':
    case '\'':
    case '(':
    case ')':
    case '*':
    case '+':
    case ',':
    case '-':
    case '.':
    case '/':
    case ':':
    case ';':
    case '<':
    case '=':
    case '>':
    case '?':
    case '@':
    case '[':
    case '\\':
    case ']':
    case '^':
    case '_':
    case '`':
    case '{':
    case '|':
    case '}':
    case '~':
        return true;
    default:
        return false;
    }
}

bool asciiEscapable(char ch) noexcept
{
    return asciiPunctuation(ch);
}

} // namespace cimplenote
