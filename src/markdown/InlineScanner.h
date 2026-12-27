#pragma once

#include "Span.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cimplenote {

// Linear-time inline scanner shared by the highlighter and the HTML renderer.
// Code spans, links, autolinks, and emphasis use one forward pass plus a
// delimiter stack: unmatched `*`, `_`, `~`, `[`, and `` ` `` never backtrack.
class InlineScanner {
public:
    static void appendEscaped(std::string& out, std::string_view text);
    static void appendHtml(std::string& out, std::string_view text);
    static void appendSpans(std::vector<Span>& out, std::string_view text, std::uint32_t base);
};

} // namespace cimplenote
