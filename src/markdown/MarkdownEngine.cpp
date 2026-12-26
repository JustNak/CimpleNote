#include "MarkdownEngine.h"
#include "HtmlRenderer.h"
#include "InlineScanner.h"

#include <cstddef>

namespace cimplenote {
namespace {

std::uint64_t g_scans = 0;

void applyListInterrupt(BlockState& st, int indent) noexcept
{
    int depth = st.listDepth();
    int ci = st.contentIndent();
    if (depth <= 0) {
        return;
    }
    // Homogeneous 2-space nested lists: each level's contentIndent is +2.
    // Loop until the remaining innermost ci no longer strictly exceeds indent,
    // matching HtmlRenderer::closeListsBeyondIndent on a full ancestor stack.
    while (depth > 0 && ci > indent) {
        --depth;
        ci -= 2;
        if (ci < 0) {
            ci = 0;
        }
    }
    if (depth <= 0) {
        st.setListDepth(0);
        st.setContentIndent(0);
        return;
    }
    st.setListDepth(depth);
    st.setContentIndent(ci);
}

int listDepthForNewItem(const BlockState& inState, int markerIndent) noexcept
{
    const int depth = inState.listDepth();
    if (depth <= 0) {
        return 1;
    }
    if (markerIndent >= inState.contentIndent()) {
        return depth >= 15 ? 15 : depth + 1;
    }
    if (markerIndent < 2) {
        return 1;
    }
    const int pad = inState.listOrdered() ? 3 : 2;
    if (markerIndent >= inState.contentIndent() - pad) {
        return depth;
    }
    const int stepped = depth - 1;
    return stepped < 1 ? 1 : stepped;
}

void addSpan(std::vector<Span>& out, std::uint32_t start, std::uint32_t end, SpanKind kind)
{
    if (end <= start) {
        return;
    }
    Span s;
    s.start = start;
    s.length = end - start;
    s.kind = kind;
    out.push_back(s);
}

std::uint32_t u32(std::size_t n) noexcept
{
    const std::uint64_t v = static_cast<std::uint64_t>(n);
    return v > 0xffffffffull ? 0xffffffffu : static_cast<std::uint32_t>(v);
}

void markQuotes(std::string_view line, int maxDepth, std::vector<Span>& spans, int& depth, std::size_t& index)
{
    depth = 0;
    const std::size_t n = line.size();
    while (depth < maxDepth && index < n) {
        const std::size_t start = index;
        std::size_t i = index;
        const int indent = countIndent(line, i);
        if (indent > 3 || i >= n || line[i] != '>') {
            break;
        }
        const std::size_t gt = i;
        ++i;
        if (i < n && line[i] == ' ') {
            ++i;
        }
        addSpan(spans, u32(gt), u32(gt + 1), SpanKind::Quote);
        (void)start;
        index = i;
        ++depth;
    }
}

} // namespace

void MarkdownEngine::resetScanCounter() noexcept
{
    g_scans = 0;
}

std::uint64_t MarkdownEngine::scanCounter() noexcept
{
    return g_scans;
}

std::string MarkdownEngine::renderHtml(std::string_view doc)
{
    return HtmlRenderer::render(doc);
}

ScanResult MarkdownEngine::scanLine(std::string_view line, BlockState inState)
{
    ++g_scans;
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    ScanResult r;
    r.outState = inState;
    r.outState.setLastBlank(false);
    r.outState.setTableCandidate(false);
    r.spans.reserve(8);

    if (inState.kind() == BlockState::Kind::Fence) {
        int qdepth = 0;
        std::size_t index = 0;
        markQuotes(line, inState.quoteDepth(), r.spans, qdepth, index);
        const std::string_view rest = line.substr(index);
        const int closeMax = fenceMatchMaxIndent(inState.listDepth(), inState.contentIndent());
        const FenceMatch close = matchFence(rest, closeMax);
        if (isFenceCloser(close, inState.fenceChar(), inState.fenceLength())) {
            addSpan(r.spans, u32(index + close.fenceAt), u32(index + close.fenceEnd), SpanKind::CodeBlock);
            r.outState.clearFence();
            r.outState.setKind(BlockState::Kind::Document);
            r.outState.setSetextCandidate(false);
            return r;
        }
        addSpan(r.spans, u32(index), u32(line.size()), SpanKind::CodeBlock);
        r.outState.setSetextCandidate(false);
        return r;
    }

    if (inState.kind() == BlockState::Kind::IndentedCode) {
        std::size_t i = 0;
        const int indent = countIndent(line, i);
        if (lineIsBlank(line) || indent >= 4) {
            addSpan(r.spans, 0, u32(line.size()), SpanKind::CodeBlock);
            r.outState.setKind(BlockState::Kind::IndentedCode);
            r.outState.setSetextCandidate(false);
            r.outState.setLastBlank(lineIsBlank(line));
            return r;
        }
        r.outState.setKind(BlockState::Kind::Document);
    }

    int qdepth = 0;
    std::size_t index = 0;
    markQuotes(line, 15, r.spans, qdepth, index);
    r.outState.setQuoteDepth(qdepth);
    const std::string_view rest = line.substr(index);
    const bool sameQuote = qdepth == inState.quoteDepth();
    if (!sameQuote) {
        r.outState.setInTable(false);
        r.outState.setTableCandidate(false);
        r.outState.setTableHeaderCols(0);
    }

    if (rest.empty() || lineIsBlank(rest)) {
        r.outState.setLastBlank(true);
        r.outState.setSetextCandidate(false);
        r.outState.setTableCandidate(false);
        r.outState.setInTable(false);
        r.outState.setKind(BlockState::Kind::Document);
        r.outState.setListDepth(0);
        r.outState.setContentIndent(0);
        return r;
    }

    if (inState.inTable() && sameQuote && rest.find('|') != std::string_view::npos) {
        addSpan(r.spans, u32(index), u32(line.size()), SpanKind::Table);
        InlineScanner::appendSpans(r.spans, rest, u32(index));
        r.outState.setInTable(true);
        r.outState.setSetextCandidate(false);
        return r;
    }

    std::size_t atxAt = 0;
    std::size_t atxEnd = 0;
    const int atx = atxHeadingLevel(rest, atxAt, atxEnd);
    if (atx > 0) {
        std::size_t hashes = 0;
        std::size_t hi = 0;
        const int atxIndent = countIndent(rest, hi);
        while (hi + hashes < rest.size() && rest[hi + hashes] == '#') {
            ++hashes;
        }
        addSpan(r.spans, u32(index + hi), u32(index + hi + hashes), SpanKind::Heading);
        InlineScanner::appendSpans(r.spans, rest.substr(atxAt, atxEnd - atxAt), u32(index + atxAt));
        r.outState.setKind(BlockState::Kind::Document);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        applyListInterrupt(r.outState, atxIndent);
        return r;
    }

    int setextLevel = 0;
    if (sameQuote && inState.setextCandidate() && isSetextUnderline(rest, setextLevel)) {
        addSpan(r.spans, u32(index), u32(line.size()), SpanKind::Heading);
        r.outState.setKind(BlockState::Kind::Document);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        return r;
    }

    if (isThematicBreak(rest)) {
        addSpan(r.spans, u32(index), u32(line.size()), SpanKind::ThematicBreak);
        r.outState.setKind(BlockState::Kind::Document);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        r.outState.setListDepth(0);
        r.outState.setContentIndent(0);
        r.outState.setListOrdered(false);
        return r;
    }

    const FenceMatch fence =
        matchFence(rest, fenceMatchMaxIndent(inState.listDepth(), inState.contentIndent()));
    if (fence.ok) {
        addSpan(r.spans, u32(index + fence.fenceAt), u32(index + fence.fenceEnd), SpanKind::CodeBlock);
        if (!fence.info.empty()) {
            const std::size_t infoAt = static_cast<std::size_t>(fence.info.data() - rest.data());
            addSpan(r.spans, u32(index + infoAt), u32(index + infoAt + fence.info.size()), SpanKind::InfoString);
        }
        applyListInterrupt(r.outState, fence.indent);
        r.outState.setFence(fence.ch, fence.length, fence.indent);
        r.outState.setQuoteDepth(qdepth);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        return r;
    }

    const ListMatch list = matchList(rest, 0);
    std::size_t bodyAt = 0;
    countIndent(rest, bodyAt);
    if (list.ok && (list.markerIndent < 4 || inState.listDepth() > 0)) {
        addSpan(r.spans, u32(index + list.markerAt), u32(index + list.afterMarker), SpanKind::ListMarker);
        if (list.task) {
            addSpan(r.spans, u32(index + list.taskAt), u32(index + list.taskAt + 3), SpanKind::TaskMarker);
            bodyAt = list.afterTask;
        } else {
            bodyAt = list.afterMarker;
        }
        InlineScanner::appendSpans(r.spans, rest.substr(bodyAt), u32(index + bodyAt));
        r.outState.setKind(BlockState::Kind::Paragraph);
        r.outState.setListDepth(listDepthForNewItem(inState, list.markerIndent));
        r.outState.setListOrdered(list.ordered);
        r.outState.setContentIndent(list.contentIndent);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        return r;
    }

    std::size_t indentAt = 0;
    const int indent = countIndent(rest, indentAt);
    if (indent >= 4 && !inState.setextCandidate() && inState.listDepth() == 0) {
        addSpan(r.spans, 0, u32(line.size()), SpanKind::CodeBlock);
        r.outState.setKind(BlockState::Kind::IndentedCode);
        r.outState.setSetextCandidate(false);
        r.outState.setInTable(false);
        r.outState.setListDepth(0);
        return r;
    }

    if (isTableDelimiterRow(rest)) {
        if (sameQuote && inState.tableCandidate()) {
            const int delimCells = countTableCells(rest);
            if (delimCells >= 1 && delimCells == inState.tableHeaderCols()) {
                addSpan(r.spans, u32(index), u32(line.size()), SpanKind::Table);
                r.outState.setInTable(true);
                r.outState.setKind(BlockState::Kind::Table);
                r.outState.setSetextCandidate(false);
                r.outState.setListDepth(0);
                return r;
            }
        }
        InlineScanner::appendSpans(r.spans, rest, u32(index));
        r.outState.setKind(BlockState::Kind::Paragraph);
        r.outState.setSetextCandidate(true);
        r.outState.setInTable(false);
        return r;
    }

    if (rest.find('|') != std::string_view::npos) {
        const int cols = countTableCells(rest);
        if (cols >= 1 && cols <= kMaxTableCols) {
            addSpan(r.spans, u32(index), u32(line.size()), SpanKind::Table);
            InlineScanner::appendSpans(r.spans, rest, u32(index));
            r.outState.setKind(BlockState::Kind::Paragraph);
            r.outState.setSetextCandidate(true);
            r.outState.setTableCandidate(true);
            r.outState.setTableHeaderCols(cols);
            return r;
        }
    }

    InlineScanner::appendSpans(r.spans, rest, u32(index));
    r.outState.setKind(BlockState::Kind::Paragraph);
    r.outState.setSetextCandidate(true);
    r.outState.setInTable(false);
    return r;
}

} // namespace cimplenote
