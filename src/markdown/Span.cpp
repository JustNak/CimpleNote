#include "Span.h"

namespace cimplenote {

bool operator==(const Span& a, const Span& b) noexcept
{
    return a.start == b.start && a.length == b.length && a.kind == b.kind;
}

const char* spanKindName(SpanKind kind) noexcept
{
    switch (kind) {
    case SpanKind::Text:
        return "Text";
    case SpanKind::Heading:
        return "Heading";
    case SpanKind::Emphasis:
        return "Emphasis";
    case SpanKind::Strong:
        return "Strong";
    case SpanKind::Strikethrough:
        return "Strikethrough";
    case SpanKind::InlineCode:
        return "InlineCode";
    case SpanKind::CodeBlock:
        return "CodeBlock";
    case SpanKind::InfoString:
        return "InfoString";
    case SpanKind::Link:
        return "Link";
    case SpanKind::Image:
        return "Image";
    case SpanKind::Quote:
        return "Quote";
    case SpanKind::ListMarker:
        return "ListMarker";
    case SpanKind::TaskMarker:
        return "TaskMarker";
    case SpanKind::ThematicBreak:
        return "ThematicBreak";
    case SpanKind::Escape:
        return "Escape";
    case SpanKind::Table:
        return "Table";
    case SpanKind::HardBreak:
        return "HardBreak";
    }
    return "?";
}

} // namespace cimplenote
