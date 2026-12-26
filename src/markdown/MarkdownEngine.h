#pragma once

#include "BlockState.h"
#include "Span.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cimplenote {

// U5a Markdown engine.
//
// Supported subset:
//   ATX (# .. ######) and setext (=== / ---) headings
//   paragraphs, thematic breaks (---, ***, ___)
//   block quotes (>), ordered (1.) and unordered (- / * / +) lists,
//     nested lists, GFM task lists (- [ ] / - [x])
//   fenced (``` / ~~~ + optional info string) and indented (4-space) code
//   inline code spans (`...` including multi-backtick)
//   emphasis (* / _), strong (** / __), strikethrough (~~)
//   inline links [text](url), autolinks <https://...>, images as links ![alt](url)
//   backslash escapes (\* \[ etc.), hard breaks (two trailing spaces or \)
//   GFM tables (header + delimiter + body)
//
// scanLine and renderHtml share the same core grammar, with exact parity for
// single lists, siblings, quotes, fences, tables, and standard 2-space nested
// lists. BlockState is a zero-allocation 31-bit int for
// QSyntaxHighlighter::setCurrentBlockState (see BlockState.h): it packs
// innermost contentIndent plus list depth 0..15, not an ancestor indent stack.
// Multi-level heterogeneous ancestor list-indent stacks (for example ordered
// outer ci=3 + nested list + indent-2 ATX) are resolved exactly by
// full-document renderHtml.
//
// Out of subset (emitted as escaped literal text):
//   raw HTML blocks, link reference definitions, HTML entities beyond
//   &amp; &lt; &gt; &quot; &apos;
//
// scanLine returns UTF-8 byte spans. scanCounter counts scanLine calls for
// incremental re-scan tests.
struct ScanResult {
    BlockState outState{};
    std::vector<Span> spans;
};

class MarkdownEngine {
public:
    MarkdownEngine() = delete;

    static ScanResult scanLine(std::string_view line, BlockState inState);
    static std::string renderHtml(std::string_view doc);

    static std::uint64_t scanCounter() noexcept;
    static void resetScanCounter() noexcept;
};

} // namespace cimplenote
