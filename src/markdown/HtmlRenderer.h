#pragma once

#include <string>
#include <string_view>

namespace cimplenote {

// HTML preview for the same block/inline grammar as MarkdownEngine::scanLine.
// Every text node is escaped (& < > " ') so raw HTML in the source cannot run.
class HtmlRenderer {
public:
    static std::string render(std::string_view doc);
};

} // namespace cimplenote
