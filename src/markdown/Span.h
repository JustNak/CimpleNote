#pragma once

#include <cstdint>

namespace cimplenote {

// Highlight spans use UTF-8 byte offsets into the scanned line.
enum class SpanKind : std::uint8_t {
    Text = 0,
    Heading = 1,
    Emphasis = 2,
    Strong = 3,
    Strikethrough = 4,
    InlineCode = 5,
    CodeBlock = 6,
    InfoString = 7,
    Link = 8,
    Image = 9,
    Quote = 10,
    ListMarker = 11,
    TaskMarker = 12,
    ThematicBreak = 13,
    Escape = 14,
    Table = 15,
    HardBreak = 16
};

struct Span {
    std::uint32_t start = 0;
    std::uint32_t length = 0;
    SpanKind kind = SpanKind::Text;
};

bool operator==(const Span& a, const Span& b) noexcept;
const char* spanKindName(SpanKind kind) noexcept;

} // namespace cimplenote
