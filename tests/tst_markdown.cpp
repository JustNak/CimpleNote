#include "MarkdownEngine.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using cimplenote::BlockState;
using cimplenote::MarkdownEngine;
using cimplenote::ScanResult;
using cimplenote::Span;
using cimplenote::SpanKind;
using cimplenote::spanKindName;

namespace {

int g_fails = 0;
int g_checks = 0;

void failAt(const char* file, int line, const std::string& msg)
{
    ++g_fails;
    std::cerr << "FAIL " << file << ":" << line << " " << msg << '\n';
}

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        ++g_checks;                                                                                                    \
        if (!(cond)) {                                                                                                 \
            failAt(__FILE__, __LINE__, #cond);                                                                         \
        }                                                                                                              \
    } while (0)

std::string spanDump(const std::vector<Span>& spans)
{
    std::string s;
    for (const Span& sp : spans) {
        s += '{';
        s += std::to_string(sp.start);
        s += ',';
        s += std::to_string(sp.length);
        s += ',';
        s += spanKindName(sp.kind);
        s += "} ";
    }
    return s;
}

void checkHtml(const char* file, int line, std::string_view md, std::string_view want)
{
    ++g_checks;
    const std::string got = MarkdownEngine::renderHtml(md);
    if (got != want) {
        failAt(file, line, "html mismatch\n  md=[" + std::string(md) + "]\n  got=[" + got + "]\n  want=["
                               + std::string(want) + "]");
    }
}

#define CHECK_HTML(md, want) checkHtml(__FILE__, __LINE__, md, want)

void checkSpans(const char* file, int line, std::string_view src, const std::vector<Span>& want)
{
    ++g_checks;
    const ScanResult r = MarkdownEngine::scanLine(src, BlockState::none());
    if (r.spans != want) {
        failAt(file, line, "spans mismatch\n  line=[" + std::string(src) + "]\n  got=" + spanDump(r.spans)
                               + "\n  want=" + spanDump(want));
    }
}

#define CHECK_SPANS(line, want) checkSpans(__FILE__, __LINE__, line, want)

Span sp(std::uint32_t start, std::uint32_t length, SpanKind kind)
{
    Span s;
    s.start = start;
    s.length = length;
    s.kind = kind;
    return s;
}

void testBlockState()
{
    const BlockState z = BlockState::none();
    CHECK(z.toInt() == 0);
    CHECK(BlockState::fromInt(-1).toInt() == 0);
    BlockState f = BlockState::none();
    f.setFence('~', 5, 2);
    f.setQuoteDepth(3);
    f.setListDepth(4);
    const std::int32_t packed = f.toInt();
    CHECK(packed >= 0);
    const BlockState g = BlockState::fromInt(packed);
    CHECK(g.kind() == BlockState::Kind::Fence);
    CHECK(g.fenceChar() == '~');
    CHECK(g.fenceLength() == 5);
    CHECK(g.fenceIndent() == 2);
    CHECK(g.quoteDepth() == 3);
    CHECK(g.listDepth() == 4);

    BlockState lf = BlockState::none();
    lf.setContentIndent(5);
    lf.setListDepth(1);
    lf.setFence('`', 3, 3);
    CHECK(lf.kind() == BlockState::Kind::Fence);
    CHECK(lf.contentIndent() == 5);
    CHECK(lf.listDepth() == 1);
    lf.clearFence();
    CHECK(lf.contentIndent() == 5);
    CHECK(lf.listDepth() == 1);
}

void testGoldens()
{
    CHECK_HTML("# Title", "<h1>Title</h1>\n");
    CHECK_HTML("## Title", "<h2>Title</h2>\n");
    CHECK_HTML("###### Six", "<h6>Six</h6>\n");
    CHECK_HTML("####### not", "<p>####### not</p>\n");
    CHECK_HTML("Heading\n===", "<h1>Heading</h1>\n");
    CHECK_HTML("Heading\n---", "<h2>Heading</h2>\n");
    CHECK_HTML("hello", "<p>hello</p>\n");
    CHECK_HTML("a\n\nb", "<p>a</p>\n<p>b</p>\n");
    CHECK_HTML("---", "<hr>\n");
    CHECK_HTML("***", "<hr>\n");
    CHECK_HTML("___", "<hr>\n");
    CHECK_HTML("> quoted", "<blockquote>\n<p>quoted</p>\n</blockquote>\n");
    CHECK_HTML("> a\n> b", "<blockquote>\n<p>a\nb</p>\n</blockquote>\n");
    CHECK_HTML("- one\n- two", "<ul>\n<li>one</li>\n<li>two</li>\n</ul>\n");
    CHECK_HTML("* one\n* two", "<ul>\n<li>one</li>\n<li>two</li>\n</ul>\n");
    CHECK_HTML("+ one", "<ul>\n<li>one</li>\n</ul>\n");
    CHECK_HTML("1. one\n2. two", "<ol>\n<li>one</li>\n<li>two</li>\n</ol>\n");
    CHECK_HTML("- [ ] todo\n- [x] done",
               "<ul>\n<li><input type=\"checkbox\" disabled> todo</li>\n"
               "<li><input type=\"checkbox\" disabled checked> done</li>\n</ul>\n");
    CHECK_HTML("```\ncode\n```", "<pre><code>code\n</code></pre>\n");
    CHECK_HTML("```cpp\nint x;\n```", "<pre><code class=\"language-cpp\">int x;\n</code></pre>\n");
    CHECK_HTML("~~~\ncode\n~~~", "<pre><code>code\n</code></pre>\n");
    CHECK_HTML("    indented", "<pre><code>indented\n</code></pre>\n");
    CHECK_HTML("`code`", "<p><code>code</code></p>\n");
    CHECK_HTML("`` a ` b ``", "<p><code>a ` b</code></p>\n");
    CHECK_HTML("*em*", "<p><em>em</em></p>\n");
    CHECK_HTML("_em_", "<p><em>em</em></p>\n");
    CHECK_HTML("**strong**", "<p><strong>strong</strong></p>\n");
    CHECK_HTML("__strong__", "<p><strong>strong</strong></p>\n");
    CHECK_HTML("~~strike~~", "<p><del>strike</del></p>\n");
    CHECK_HTML("***both***", "<p><em><strong>both</strong></em></p>\n");
    CHECK_HTML("[text](https://ex.com)", "<p><a href=\"https://ex.com\">text</a></p>\n");
    CHECK_HTML("<https://ex.com/a>", "<p><a href=\"https://ex.com/a\">https://ex.com/a</a></p>\n");
    CHECK_HTML("![alt](https://ex.com/i.png)", "<p><a href=\"https://ex.com/i.png\">alt</a></p>\n");
    CHECK_HTML("\\*not em\\*", "<p>*not em*</p>\n");
    CHECK_HTML("hard  \nbreak", "<p>hard<br>\nbreak</p>\n");
    CHECK_HTML("hard\\\nbreak", "<p>hard<br>\nbreak</p>\n");
    CHECK_HTML("| A | B |\n| --- | --- |\n| 1 | 2 |",
               "<table>\n<thead>\n<tr>\n<th>A</th>\n<th>B</th>\n</tr>\n</thead>\n"
               "<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n</tbody>\n</table>\n");
    CHECK_HTML("<div>raw</div>", "<p>&lt;div&gt;raw&lt;/div&gt;</p>\n");
    CHECK_HTML("[ref]: /url", "<p>[ref]: /url</p>\n");
    CHECK_HTML("&nbsp; &amp;", "<p>&amp;nbsp; &amp;amp;</p>\n");
    CHECK_HTML("a < b > c \" q ' z", "<p>a &lt; b &gt; c &quot; q &apos; z</p>\n");
    CHECK_HTML("- outer\n  - inner",
               "<ul>\n<li>outer\n<ul>\n<li>inner</li>\n</ul>\n</li>\n</ul>\n");

    CHECK_SPANS("# Title", (std::vector<Span>{sp(0, 1, SpanKind::Heading)}));
    CHECK_SPANS("***", (std::vector<Span>{sp(0, 3, SpanKind::ThematicBreak)}));
    CHECK_SPANS("> hi", (std::vector<Span>{sp(0, 1, SpanKind::Quote)}));
    CHECK_SPANS("- item", (std::vector<Span>{sp(0, 2, SpanKind::ListMarker)}));
    CHECK_SPANS("- [x] done",
                (std::vector<Span>{sp(0, 2, SpanKind::ListMarker), sp(2, 3, SpanKind::TaskMarker)}));
    CHECK_SPANS("`code`", (std::vector<Span>{sp(0, 6, SpanKind::InlineCode)}));
    CHECK_SPANS("*em*", (std::vector<Span>{sp(0, 4, SpanKind::Emphasis)}));
    CHECK_SPANS("**strong**", (std::vector<Span>{sp(0, 10, SpanKind::Strong)}));
    CHECK_SPANS("~~z~~", (std::vector<Span>{sp(0, 5, SpanKind::Strikethrough)}));
    CHECK_SPANS("[t](u)", (std::vector<Span>{sp(0, 6, SpanKind::Link)}));
    CHECK_SPANS("![a](u)", (std::vector<Span>{sp(0, 7, SpanKind::Image)}));
    CHECK_SPANS("\\*", (std::vector<Span>{sp(0, 2, SpanKind::Escape)}));
    CHECK_SPANS("hard  ", (std::vector<Span>{sp(4, 2, SpanKind::HardBreak)}));
    CHECK_SPANS("```cpp",
                (std::vector<Span>{sp(0, 3, SpanKind::CodeBlock), sp(3, 3, SpanKind::InfoString)}));
    CHECK_HTML("> > nested", "<blockquote>\n<blockquote>\n<p>nested</p>\n</blockquote>\n</blockquote>\n");
}

void testUtf8()
{
    // KHMER LETTER SA U+179F is E1 9E 9F (3 bytes). Grinning face U+1F600 is F0 9F 98 80 (4 bytes).
    const std::string khmer = "\xE1\x9E\x9F";
    const std::string emoji = "\xF0\x9F\x98\x80";
    const std::string line = khmer + " *" + khmer + "* " + emoji;
    // bytes: [0,3) khmer, [3,4) space, [4,5) '*', [5,8) khmer, [8,9) '*', [9,10) space, [10,14) emoji
    CHECK_SPANS(line, (std::vector<Span>{sp(4, 5, SpanKind::Emphasis)}));
    const std::string html = MarkdownEngine::renderHtml(line);
    const std::string want = "<p>" + khmer + " <em>" + khmer + "</em> " + emoji + "</p>\n";
    CHECK(html == want);
}

std::vector<int32_t> scanAll(const std::vector<std::string>& lines)
{
    std::vector<int32_t> stored;
    stored.reserve(lines.size());
    BlockState st = BlockState::none();
    for (const std::string& ln : lines) {
        const ScanResult r = MarkdownEngine::scanLine(ln, st);
        stored.push_back(r.outState.toInt());
        st = r.outState;
    }
    return stored;
}

std::uint64_t rescanUntilStable(const std::vector<std::string>& lines, const std::vector<int32_t>& stored,
                                std::size_t from)
{
    MarkdownEngine::resetScanCounter();
    BlockState st = from == 0 ? BlockState::none() : BlockState::fromInt(stored[from - 1]);
    for (std::size_t i = from; i < lines.size(); ++i) {
        const ScanResult r = MarkdownEngine::scanLine(lines[i], st);
        if (r.outState.toInt() == stored[i]) {
            break;
        }
        st = r.outState;
    }
    return MarkdownEngine::scanCounter();
}

void testIncremental()
{
    constexpr int kLines = 10000;
    std::vector<std::string> lines;
    lines.reserve(static_cast<std::size_t>(kLines));
    for (int i = 0; i < kLines; ++i) {
        lines.push_back("Line " + std::to_string(i) + " with **bold** text.");
    }
    MarkdownEngine::resetScanCounter();
    const std::vector<int32_t> stored = scanAll(lines);
    CHECK(MarkdownEngine::scanCounter() == static_cast<std::uint64_t>(kLines));

    lines[5000] = "Line 5000 EDITED with **bold** text.";
    const std::uint64_t mid = rescanUntilStable(lines, stored, 5000);
    CHECK(mid >= 1);
    CHECK(mid <= 2);

    // Fence opener/closer: a short fence in the middle of 10k lines.
    lines.clear();
    for (int i = 0; i < 4980; ++i) {
        lines.push_back("para " + std::to_string(i));
    }
    lines.push_back("```");
    for (int i = 0; i < 18; ++i) {
        lines.push_back("code body " + std::to_string(i));
    }
    lines.push_back("```");
    for (int i = 0; i < 5000; ++i) {
        lines.push_back("tail " + std::to_string(i));
    }
    CHECK(lines.size() == 10000);
    const std::vector<int32_t> fenceStored = scanAll(lines);
    const std::size_t opener = 4980;
    lines[opener] = "```cpp";
    const std::uint64_t fenceScans = rescanUntilStable(lines, fenceStored, opener);
    CHECK(fenceScans >= 1);
    CHECK(fenceScans <= 2);

    std::vector<std::string> openerChange = {"plain", "still a paragraph", "also para"};
    const std::vector<int32_t> openerStored = scanAll(openerChange);
    openerChange[0] = "```cpp";
    const std::uint64_t opened = rescanUntilStable(openerChange, openerStored, 0);
    CHECK(opened >= 3);

    const std::size_t closer = opener + 19;
    lines[opener] = "```";
    lines[closer] = "```   ";
    const std::uint64_t closeScans = rescanUntilStable(lines, fenceStored, closer);
    CHECK(closeScans >= 1);
    CHECK(closeScans <= 2);

    lines[closer] = "```";
    lines[opener + 1] = "code body 0 edited";
    const std::uint64_t bodyScans = rescanUntilStable(lines, fenceStored, opener + 1);
    CHECK(bodyScans >= 1);
    CHECK(bodyScans <= 2);
}

void timePathol(const char* name, const std::string& doc)
{
    const auto t0 = std::chrono::steady_clock::now();
    const std::string html = MarkdownEngine::renderHtml(doc);
    const ScanResult spans = MarkdownEngine::scanLine(doc, BlockState::none());
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "PATHOL " << name << ": " << ms << " ms html_bytes=" << html.size()
              << " spans=" << spans.spans.size() << '\n';
    CHECK(ms < 1000.0);
    CHECK(!html.empty());
}

void testPathological()
{
    timePathol("x+50k*", "x" + std::string(50000, '*'));
    std::string starUnderscore;
    starUnderscore.reserve(50000);
    for (int i = 0; i < 25000; ++i) {
        starUnderscore += "*_";
    }
    timePathol("25k*_", starUnderscore);
    timePathol("50k[", std::string(50000, '['));
    timePathol("80k-url", "[a](" + std::string(80000, 'x') + ")");
    timePathol("50k\\\\", std::string(50000, '\\'));
}

void testPerf()
{
    std::string doc;
    doc.reserve(1200 * 1024);
    int n = 0;
    while (doc.size() < 1024 * 1024) {
        doc += "# Heading ";
        doc += std::to_string(n);
        doc += "\n\nA paragraph with **bold**, *em*, `code`, ~~strike~~, and a [link](https://ex.com/";
        doc += std::to_string(n);
        doc += ").\n\n- item one\n- item two\n\n```cpp\nint x = ";
        doc += std::to_string(n);
        doc += ";\n```\n\n";
        ++n;
    }
    const double mb = static_cast<double>(doc.size()) / (1024.0 * 1024.0);
    volatile std::size_t sink = MarkdownEngine::renderHtml(doc).size();
    double bestMs = 1.0e9;
    std::string html;
    for (int run = 0; run < 25; ++run) {
        const auto t0 = std::chrono::steady_clock::now();
        html = MarkdownEngine::renderHtml(doc);
        const auto t1 = std::chrono::steady_clock::now();
        sink += html.size();
        const double msRun = std::chrono::duration<double, std::milli>(t1 - t0).count();
        if (msRun < bestMs) {
            bestMs = msRun;
        }
    }
    const double ms = bestMs;
    const double mbs = (ms > 0.0) ? (mb / (ms / 1000.0)) : 0.0;
    std::cout << "PERF renderHtml 1MB: " << ms << " ms  " << mbs << " MB/s  html_bytes=" << html.size() << '\n';

    const std::string block = "A single highlighter line with **bold** *em* `code` [a](u) and plain text.";
    const BlockState st = BlockState::none();
    sink += MarkdownEngine::scanLine(block, st).spans.size();
    const int iters = 2000;
    const auto s0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
        sink += MarkdownEngine::scanLine(block, st).spans.size();
    }
    const auto s1 = std::chrono::steady_clock::now();
    const double scanMs = std::chrono::duration<double, std::milli>(s1 - s0).count() / static_cast<double>(iters);
    std::cout << "PERF scanLine: " << scanMs << " ms  (mean of " << iters << ")\n";
    (void)sink;

#ifdef NDEBUG
#if defined(_MSC_VER)
    CHECK(mbs >= 80.0);
    CHECK(ms < 13.0);
#else
    CHECK(mbs >= 120.0);
    CHECK(ms < 9.0);
#endif
    CHECK(scanMs < 0.5);
#endif
    CHECK(scanMs < 5.0);
}

bool hasKind(const std::vector<Span>& spans, SpanKind kind)
{
    for (const Span& s : spans) {
        if (s.kind == kind) {
            return true;
        }
    }
    return false;
}

void expectListState(const char* file, int line, const ScanResult& r, int depth, int ci)
{
    ++g_checks;
    if (r.outState.listDepth() != depth || r.outState.contentIndent() != ci) {
        failAt(file, line,
               "listDepth/contentIndent got " + std::to_string(r.outState.listDepth()) + "/"
                   + std::to_string(r.outState.contentIndent()) + " want " + std::to_string(depth) + "/"
                   + std::to_string(ci));
    }
}

#define CHECK_LIST_STATE(r, depth, ci) expectListState(__FILE__, __LINE__, r, depth, ci)

void testCheckerR1()
{
    // 1. Dangerous URL schemes: no live href.
    CHECK_HTML("[click](javascript:alert(1))", "<p>[click](javascript:alert(1))</p>\n");
    CHECK_HTML("![x](javascript:alert(1))", "<p>![x](javascript:alert(1))</p>\n");
    CHECK_HTML("[d](data:text/html,<script>alert(1)</script>)",
               "<p>[d](data:text/html,&lt;script&gt;alert(1)&lt;/script&gt;)</p>\n");
    CHECK_HTML("[x]( JAVASCRIPT:alert(1))", "<p>[x]( JAVASCRIPT:alert(1))</p>\n");
    CHECK_HTML("[click](javascript%3Aalert(1))", "<p>[click](javascript%3Aalert(1))</p>\n");
    CHECK_HTML("[click](javascript%3aalert(1))", "<p>[click](javascript%3aalert(1))</p>\n");
    CHECK(MarkdownEngine::renderHtml("[click](javascript:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("![x](javascript:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[d](data:text/html,<script>alert(1)</script>)").find("href=")
          == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x]( JAVASCRIPT:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[click](javascript%3Aalert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[click](javascript%3aalert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript&#58;alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript&#x3a;alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript&colon;alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript%253Aalert(1))").find("href=") == std::string::npos);
    CHECK_HTML("[x](javascript&#58;alert(1))", "<p>[x](javascript&amp;#58;alert(1))</p>\n");
    CHECK_HTML("[x](javascript&#x3a;alert(1))", "<p>[x](javascript&amp;#x3a;alert(1))</p>\n");
    CHECK_HTML("[x](javascript&colon;alert(1))", "<p>[x](javascript&amp;colon;alert(1))</p>\n");
    CHECK_HTML("[x](javascript%253Aalert(1))", "<p>[x](javascript%253Aalert(1))</p>\n");
    CHECK(MarkdownEngine::renderHtml("[x](javascript&#9;:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript&#x09;:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](java&#x73;cript:alert(1))").find("href=") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("[x](javascript&#58alert(1))").find("href=") == std::string::npos);
    CHECK_HTML("[x](javascript&#9;:alert(1))", "<p>[x](javascript&amp;#9;:alert(1))</p>\n");
    CHECK_HTML("[x](javascript&#x09;:alert(1))", "<p>[x](javascript&amp;#x09;:alert(1))</p>\n");
    CHECK_HTML("[x](java&#x73;cript:alert(1))", "<p>[x](java&amp;#x73;cript:alert(1))</p>\n");
    CHECK_HTML("[x](javascript&#58alert(1))", "<p>[x](javascript&amp;#58alert(1))</p>\n");
    CHECK_HTML("[ok](https://ex.com)", "<p><a href=\"https://ex.com\">ok</a></p>\n");
    CHECK_HTML("[ok](/rel)", "<p><a href=\"/rel\">ok</a></p>\n");
    CHECK_HTML("[ok](#frag)", "<p><a href=\"#frag\">ok</a></p>\n");
    CHECK_HTML("[ok](mailto:a@b.com)", "<p><a href=\"mailto:a@b.com\">ok</a></p>\n");
    CHECK_HTML("[ok](http%3A//example.com)", "<p><a href=\"http%3A//example.com\">ok</a></p>\n");
    CHECK_HTML("[ok](foo/bar.md)", "<p><a href=\"foo/bar.md\">ok</a></p>\n");
    CHECK_HTML("[ok](foo%20bar.md)", "<p><a href=\"foo%20bar.md\">ok</a></p>\n");
    CHECK_HTML("[ok](#section)", "<p><a href=\"#section\">ok</a></p>\n");
    CHECK_HTML("[ok](./a:b)", "<p><a href=\"./a:b\">ok</a></p>\n");
    CHECK_HTML("[ok](foo#bar)", "<p><a href=\"foo#bar\">ok</a></p>\n");
    const std::string tableJs = "| h |\n| --- |\n| [click](javascript:alert(1)) |\n";
    const std::string tableHtml = MarkdownEngine::renderHtml(tableJs);
    CHECK(tableHtml.find("href=") == std::string::npos);

    // 2. Overlapping inline atoms: code span then a later link.
    CHECK_HTML("`a\\*b` [z](http://x.com)",
               "<p><code>a\\*b</code> <a href=\"http://x.com\">z</a></p>\n");
    CHECK_HTML("`x <https://a.com> y` [z](http://b.com)",
               "<p><code>x &lt;https://a.com&gt; y</code> <a href=\"http://b.com\">z</a></p>\n");
    {
        const ScanResult r1 = MarkdownEngine::scanLine("`a\\*b` [z](http://x.com)", BlockState::none());
        CHECK(hasKind(r1.spans, SpanKind::InlineCode));
        CHECK(hasKind(r1.spans, SpanKind::Link));
        const ScanResult r2 =
            MarkdownEngine::scanLine("`x <https://a.com> y` [z](http://b.com)", BlockState::none());
        CHECK(hasKind(r2.spans, SpanKind::InlineCode));
        CHECK(hasKind(r2.spans, SpanKind::Link));
    }

    // 3. List + blank + 4-space indent: both paths treat as code, never <p> in <ul>.
    const std::string listBlankCode = "- item\n\n    code\n";
    const std::string listBlankHtml = MarkdownEngine::renderHtml(listBlankCode);
    CHECK(listBlankHtml.find("<ul>\n<p>") == std::string::npos);
    CHECK(listBlankHtml.find("<ul>\n<li>") != std::string::npos);
    CHECK(listBlankHtml.find("<pre><code>") != std::string::npos);
    CHECK(listBlankHtml.find("code") != std::string::npos);
    CHECK_HTML(listBlankCode, "<ul>\n<li>item</li>\n</ul>\n<pre><code>code\n\n</code></pre>\n");
    {
        BlockState st = BlockState::none();
        const ScanResult a = MarkdownEngine::scanLine("- item", st);
        const ScanResult b = MarkdownEngine::scanLine("", a.outState);
        const ScanResult c = MarkdownEngine::scanLine("    code", b.outState);
        CHECK(hasKind(c.spans, SpanKind::CodeBlock));
        CHECK(b.outState.listDepth() == 0);
    }

    // 4. Fence closer uses the same predicate: 70-tick opener ignores 63 ticks.
    {
        const std::string open70(70, '`');
        const std::string close63(63, '`');
        const std::string close70(70, '`');
        const std::string doc = open70 + "\nkept\n" + close63 + "\nstill\n" + close70 + "\n";
        const std::string html = MarkdownEngine::renderHtml(doc);
        CHECK(html.find("kept") != std::string::npos);
        CHECK(html.find("still") != std::string::npos);
        CHECK(html.find("<pre><code>") != std::string::npos);
        BlockState st = BlockState::none();
        const ScanResult op = MarkdownEngine::scanLine(open70, st);
        CHECK(op.outState.kind() == BlockState::Kind::Fence);
        CHECK(op.outState.fenceLength() == 70);
        const ScanResult mid = MarkdownEngine::scanLine(close63, op.outState);
        CHECK(mid.outState.kind() == BlockState::Kind::Fence);
        const ScanResult cl = MarkdownEngine::scanLine(close70, mid.outState);
        CHECK(cl.outState.kind() != BlockState::Kind::Fence);
    }

    // 5. Quoted fence consumes only the fence quoteDepth.
    CHECK_HTML("> ```\n> > nested-as-code?\n> ```\n",
               "<blockquote>\n<pre><code>&gt; nested-as-code?\n</code></pre>\n</blockquote>\n");

    // 6. 33 backticks never match 32.
    {
        const std::string t33(33, '`');
        const std::string t32(32, '`');
        const std::string md = t33 + "x" + t32;
        CHECK_HTML(md, "<p>" + md + "</p>\n");
        const ScanResult r = MarkdownEngine::scanLine(md, BlockState::none());
        CHECK(!hasKind(r.spans, SpanKind::InlineCode));
    }

    // 7. Nested brackets in link text.
    CHECK_HTML("[a [b] c](http://ex.com)", "<p><a href=\"http://ex.com\">a [b] c</a></p>\n");

    // 8. Bare CR is a line break.
    CHECK_HTML("# H\rpara", "<h1>H</h1>\n<p>para</p>\n");
    CHECK_HTML("a\rb", "<p>a\nb</p>\n");

    // 9. Delimiter-only row is not a table.
    CHECK_HTML("| --- |\n| a | b |\n", "<p>| --- |\n| a | b |</p>\n");
    {
        const ScanResult delim = MarkdownEngine::scanLine("| --- |", BlockState::none());
        CHECK(!hasKind(delim.spans, SpanKind::Table));
        CHECK(!delim.outState.inTable());
        const ScanResult hdr = MarkdownEngine::scanLine("| A | B |", BlockState::none());
        CHECK(hdr.outState.tableCandidate());
        CHECK(hdr.outState.tableHeaderCols() == 2);
        const ScanResult mismatch = MarkdownEngine::scanLine("| --- |", hdr.outState);
        CHECK(!hasKind(mismatch.spans, SpanKind::Table));
        CHECK(!mismatch.outState.inTable());
        const ScanResult real = MarkdownEngine::scanLine("| --- | --- |", hdr.outState);
        CHECK(hasKind(real.spans, SpanKind::Table));
        CHECK(real.outState.inTable());
    }

    // 12. Nested lists are inside the parent <li>.
    CHECK(MarkdownEngine::renderHtml("- outer\n  - inner").find("</li>\n<ul>") == std::string::npos);

    // 13. Link inner emphasis is visible to scanLine.
    {
        const std::string src = "[*em*](https://ex.com)";
        const ScanResult r = MarkdownEngine::scanLine(src, BlockState::none());
        CHECK(hasKind(r.spans, SpanKind::Link));
        CHECK(hasKind(r.spans, SpanKind::Emphasis));
        CHECK_HTML(src, "<p><a href=\"https://ex.com\"><em>em</em></a></p>\n");
    }

    BlockState packed = BlockState::none();
    packed.setFence('`', 70, 3);
    packed.setTableCandidate(true);
    const BlockState round = BlockState::fromInt(packed.toInt());
    CHECK(round.fenceLength() == 70);
    CHECK(round.tableCandidate());
    CHECK(round.toInt() >= 0);

    const std::string nest3 =
        "<ul>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c</li>\n</ul>\n</li>\n</ul>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n  - b\n    - c", nest3);
    CHECK_HTML("- outer\n    - inner",
               "<ul>\n<li>outer\n<ul>\n<li>inner</li>\n</ul>\n</li>\n</ul>\n");
    CHECK_HTML("- a\n\t- b", "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n</ul>\n");
    CHECK(MarkdownEngine::renderHtml("- a\n  - b\n    - c").find("</li>\n<ul>") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("- a\n  - b\n    - c").find("<p>") == std::string::npos);
    {
        const ScanResult la = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(hasKind(la.spans, SpanKind::ListMarker));
        const ScanResult lb = MarkdownEngine::scanLine("  - b", la.outState);
        CHECK(hasKind(lb.spans, SpanKind::ListMarker));
        const ScanResult lc = MarkdownEngine::scanLine("    - c", lb.outState);
        CHECK(hasKind(lc.spans, SpanKind::ListMarker));
        const ScanResult lo = MarkdownEngine::scanLine("- outer", BlockState::none());
        const ScanResult li = MarkdownEngine::scanLine("    - inner", lo.outState);
        CHECK(hasKind(li.spans, SpanKind::ListMarker));
        const ScanResult ta = MarkdownEngine::scanLine("- a", BlockState::none());
        const ScanResult tb = MarkdownEngine::scanLine("\t- b", ta.outState);
        CHECK(hasKind(tb.spans, SpanKind::ListMarker));
    }

    const std::string unpipedTable =
        "<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
        "<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n</tbody>\n</table>\n";
    CHECK_HTML("a | b\n--- | ---\n1 | 2", unpipedTable);
    {
        const ScanResult hdr = MarkdownEngine::scanLine("a | b", BlockState::none());
        CHECK(hasKind(hdr.spans, SpanKind::Table));
        CHECK(hdr.outState.tableCandidate());
        const ScanResult delim = MarkdownEngine::scanLine("--- | ---", hdr.outState);
        CHECK(hasKind(delim.spans, SpanKind::Table));
        CHECK(delim.outState.inTable());
        const ScanResult body = MarkdownEngine::scanLine("1 | 2", delim.outState);
        CHECK(hasKind(body.spans, SpanKind::Table));
    }

    CHECK_HTML("a | b\n| --- |", "<p>a | b\n| --- |</p>\n");
    CHECK_HTML("a | b | c\n--- | ---\n1 | 2 | 3", "<p>a | b | c\n--- | ---\n1 | 2 | 3</p>\n");
    CHECK(MarkdownEngine::renderHtml("a | b\n| --- |").find("<table>") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("a | b | c\n--- | ---\n1 | 2 | 3").find("<table>") == std::string::npos);
    {
        const ScanResult hdr = MarkdownEngine::scanLine("a | b", BlockState::none());
        CHECK(hdr.outState.tableCandidate());
        CHECK(hdr.outState.tableHeaderCols() == 2);
        const ScanResult bad = MarkdownEngine::scanLine("| --- |", hdr.outState);
        CHECK(!hasKind(bad.spans, SpanKind::Table));
        CHECK(!bad.outState.inTable());
        const ScanResult hdr3 = MarkdownEngine::scanLine("a | b | c", BlockState::none());
        CHECK(hdr3.outState.tableHeaderCols() == 3);
        const ScanResult bad3 = MarkdownEngine::scanLine("--- | ---", hdr3.outState);
        CHECK(!hasKind(bad3.spans, SpanKind::Table));
        CHECK(!bad3.outState.inTable());
    }
    CHECK_HTML("a | b\n| --- | --- |\n1 | 2", unpipedTable);
    {
        const ScanResult hdr = MarkdownEngine::scanLine("a | b", BlockState::none());
        const ScanResult delim = MarkdownEngine::scanLine("| --- | --- |", hdr.outState);
        CHECK(hasKind(delim.spans, SpanKind::Table));
        CHECK(delim.outState.inTable());
        const ScanResult body = MarkdownEngine::scanLine("1 | 2", delim.outState);
        CHECK(hasKind(body.spans, SpanKind::Table));
    }

    CHECK_HTML("- a | b", "<ul>\n<li>a | b</li>\n</ul>\n");
    CHECK_HTML("- [ ] a | b", "<ul>\n<li><input type=\"checkbox\" disabled> a | b</li>\n</ul>\n");
    CHECK_HTML("    a | b", "<pre><code>a | b\n</code></pre>\n");
    CHECK(MarkdownEngine::renderHtml("- a | b\n--- | ---").find("<table>") == std::string::npos);
    {
        const ScanResult listPipe = MarkdownEngine::scanLine("- a | b", BlockState::none());
        CHECK(hasKind(listPipe.spans, SpanKind::ListMarker));
        CHECK(!hasKind(listPipe.spans, SpanKind::Table));
        const ScanResult taskPipe = MarkdownEngine::scanLine("- [ ] a | b", BlockState::none());
        CHECK(hasKind(taskPipe.spans, SpanKind::ListMarker));
        CHECK(hasKind(taskPipe.spans, SpanKind::TaskMarker));
        CHECK(!hasKind(taskPipe.spans, SpanKind::Table));
        const ScanResult codePipe = MarkdownEngine::scanLine("    a | b", BlockState::none());
        CHECK(hasKind(codePipe.spans, SpanKind::CodeBlock));
        CHECK(!hasKind(codePipe.spans, SpanKind::Table));
        const ScanResult afterList = MarkdownEngine::scanLine("--- | ---", listPipe.outState);
        CHECK(!hasKind(afterList.spans, SpanKind::Table));
        CHECK(!afterList.outState.inTable());
    }

    BlockState cols = BlockState::none();
    cols.setTableHeaderCols(7);
    cols.setTableCandidate(true);
    const BlockState colsRound = BlockState::fromInt(cols.toInt());
    CHECK(colsRound.tableHeaderCols() == 7);
    CHECK(colsRound.tableCandidate());
    CHECK(colsRound.toInt() >= 0);

    const std::string quotedUnpiped =
        "<blockquote>\n<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
        "<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n</tbody>\n</table>\n</blockquote>\n";
    const std::string quotedPiped =
        "<blockquote>\n<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
        "<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n</tbody>\n</table>\n</blockquote>\n";
    CHECK_HTML("> a | b\n> --- | ---\n> 1 | 2", quotedUnpiped);
    CHECK_HTML("> | a | b |\n> | --- | --- |\n> | 1 | 2 |", quotedPiped);
    CHECK_HTML("> foo\n> ---", "<blockquote>\n<h2>foo</h2>\n</blockquote>\n");
    CHECK(MarkdownEngine::renderHtml("> a | b\n--- | ---").find("<table>") == std::string::npos);
    {
        const ScanResult qh = MarkdownEngine::scanLine("> a | b", BlockState::none());
        CHECK(hasKind(qh.spans, SpanKind::Quote));
        CHECK(hasKind(qh.spans, SpanKind::Table));
        CHECK(qh.outState.tableCandidate());
        CHECK(qh.outState.quoteDepth() == 1);
        const ScanResult qd = MarkdownEngine::scanLine("> --- | ---", qh.outState);
        CHECK(hasKind(qd.spans, SpanKind::Table));
        CHECK(qd.outState.inTable());
        const ScanResult qb = MarkdownEngine::scanLine("> 1 | 2", qd.outState);
        CHECK(hasKind(qb.spans, SpanKind::Table));
        const ScanResult cross = MarkdownEngine::scanLine("--- | ---", qh.outState);
        CHECK(!hasKind(cross.spans, SpanKind::Table));
        CHECK(!cross.outState.inTable());
        const ScanResult qf = MarkdownEngine::scanLine("> foo", BlockState::none());
        CHECK(qf.outState.setextCandidate());
        const ScanResult qs = MarkdownEngine::scanLine("> ---", qf.outState);
        CHECK(hasKind(qs.spans, SpanKind::Heading));
        const ScanResult qcross = MarkdownEngine::scanLine("---", qf.outState);
        CHECK(!hasKind(qcross.spans, SpanKind::Heading));
    }

    auto quoteInsideTable = [](const std::string& html) {
        std::size_t t = 0;
        while ((t = html.find("<table>", t)) != std::string::npos) {
            std::size_t end = html.find("</table>", t);
            if (end == std::string::npos) {
                end = html.size();
            }
            const std::string slice = html.substr(t, end - t);
            if (slice.find("<blockquote") != std::string::npos
                || slice.find("</blockquote") != std::string::npos) {
                return true;
            }
            t = end + 1;
        }
        return false;
    };
    CHECK(!quoteInsideTable(MarkdownEngine::renderHtml("> a | b\n> --- | ---\n> 1 | 2")));
    CHECK(!quoteInsideTable(MarkdownEngine::renderHtml("a | b\n--- | ---\n> 1 | 2")));
    CHECK(!quoteInsideTable(MarkdownEngine::renderHtml("> a | b\n--- | ---\n1 | 2")));
    CHECK(!quoteInsideTable(MarkdownEngine::renderHtml("> a | b\n> --- | ---\n1 | 2")));
    CHECK_HTML("a | b\n--- | ---\n> 1 | 2",
               "<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
               "<tbody>\n</tbody>\n</table>\n<blockquote>\n<p>1 | 2</p>\n</blockquote>\n");
    {
        const ScanResult hdr = MarkdownEngine::scanLine("a | b", BlockState::none());
        const ScanResult delim = MarkdownEngine::scanLine("--- | ---", hdr.outState);
        CHECK(delim.outState.inTable());
        const ScanResult quotedBody = MarkdownEngine::scanLine("> 1 | 2", delim.outState);
        CHECK(!quotedBody.outState.inTable());
        CHECK(quotedBody.outState.quoteDepth() == 1);
    }

    const std::string atxInTable =
        "<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
        "<tbody>\n<tr>\n<td># h</td>\n<td>x</td>\n</tr>\n"
        "<tr>\n<td>c</td>\n<td>d</td>\n</tr>\n</tbody>\n</table>\n";
    CHECK_HTML("a | b\n--- | ---\n# h | x\nc | d", atxInTable);
    CHECK_HTML("a | b\n--- | ---\n``` | x",
               "<table>\n<thead>\n<tr>\n<th>a</th>\n<th>b</th>\n</tr>\n</thead>\n"
               "<tbody>\n<tr>\n<td>```</td>\n<td>x</td>\n</tr>\n</tbody>\n</table>\n");
    {
        const ScanResult hdr = MarkdownEngine::scanLine("a | b", BlockState::none());
        const ScanResult delim = MarkdownEngine::scanLine("--- | ---", hdr.outState);
        CHECK(delim.outState.inTable());
        const ScanResult atx = MarkdownEngine::scanLine("# h | x", delim.outState);
        CHECK(hasKind(atx.spans, SpanKind::Table));
        CHECK(!hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.inTable());
        const ScanResult body = MarkdownEngine::scanLine("c | d", atx.outState);
        CHECK(hasKind(body.spans, SpanKind::Table));
        const ScanResult fence = MarkdownEngine::scanLine("``` | x", delim.outState);
        CHECK(hasKind(fence.spans, SpanKind::Table));
        CHECK(!hasKind(fence.spans, SpanKind::CodeBlock));
        CHECK(fence.outState.inTable());
    }
}

int countNeedle(std::string_view hay, std::string_view needle)
{
    int n = 0;
    for (std::size_t p = 0; (p = hay.find(needle, p)) != std::string_view::npos; p += needle.size()) {
        ++n;
    }
    return n;
}

void testScanPoolCapAndListSwitch()
{
    const std::string nestLinks = "[[[[[[[[[*x*](a) trailing](a)](a)](a)](a)](a)](a)](a)](a)";
    const std::string nestStrong = "[[[[[[[[**[*x*](a) tail**](a)](a)](a)](a)](a)](a)](a)](a)";
    CHECK(nestLinks.size() == 57);
    CHECK(nestStrong.size() == 57);

    const std::string nestLinksHtml = "<p><a href=\"a\">[[*x*](a) trailing](a)</a></p>\n";
    const std::string nestStrongHtml = "<p><a href=\"a\">[**[*x*](a) tail**](a)</a></p>\n";
    CHECK_HTML(nestLinks, nestLinksHtml);
    CHECK_HTML(nestStrong, nestStrongHtml);

    const std::string gotLinks = MarkdownEngine::renderHtml(nestLinks);
    const std::string gotStrong = MarkdownEngine::renderHtml(nestStrong);
    CHECK(gotLinks.find("trailing") != std::string::npos);
    CHECK(gotStrong.find("tail") != std::string::npos);
    CHECK(countNeedle(gotLinks, "<a href=\"a\">") == 1);
    CHECK(countNeedle(gotLinks, "</a>") == 1);
    CHECK(countNeedle(gotStrong, "<a href=\"a\">") == 1);
    CHECK(countNeedle(gotStrong, "</a>") == 1);
    CHECK(gotLinks.find("<a href=\"a\"><a") == std::string::npos);
    CHECK(gotStrong.find("<a href=\"a\"><a") == std::string::npos);
    {
        const ScanResult sl = MarkdownEngine::scanLine(nestLinks, BlockState::none());
        CHECK(hasKind(sl.spans, SpanKind::Link));
        const ScanResult ss = MarkdownEngine::scanLine(nestStrong, BlockState::none());
        CHECK(hasKind(ss.spans, SpanKind::Link));
    }

    std::string deep;
    deep.reserve(100000 * 5 + 8);
    for (int i = 0; i < 100000; ++i) {
        deep.push_back('[');
    }
    deep.push_back('x');
    for (int i = 0; i < 100000; ++i) {
        deep += "](a)";
    }
    const auto tHtml0 = std::chrono::steady_clock::now();
    const std::string deepHtml = MarkdownEngine::renderHtml(deep);
    const auto tHtml1 = std::chrono::steady_clock::now();
    const auto tScan0 = std::chrono::steady_clock::now();
    const ScanResult deepScan = MarkdownEngine::scanLine(deep, BlockState::none());
    const auto tScan1 = std::chrono::steady_clock::now();
    const double htmlMs = std::chrono::duration<double, std::milli>(tHtml1 - tHtml0).count();
    const double scanMs = std::chrono::duration<double, std::milli>(tScan1 - tScan0).count();
    std::cout << "PATHOL 100k-nested-links renderHtml: " << htmlMs << " ms html_bytes=" << deepHtml.size()
              << '\n';
    std::cout << "PATHOL 100k-nested-links scanLine: " << scanMs << " ms spans=" << deepScan.spans.size()
              << '\n';
    CHECK(!deepHtml.empty());
    CHECK(deepHtml.find('x') != std::string::npos);
    CHECK(countNeedle(deepHtml, "<a href=\"a\">") == countNeedle(deepHtml, "</a>"));
    CHECK(countNeedle(deepHtml, "<a href=\"a\">") == 1);
    CHECK(deepHtml.find("<a href=\"a\"><a") == std::string::npos);
    CHECK(hasKind(deepScan.spans, SpanKind::Link));
    CHECK(static_cast<int>(deepScan.spans.size()) == 7);
#ifdef NDEBUG
    CHECK(htmlMs < 60.0);
    CHECK(scanMs < 60.0);
#endif

    CHECK_HTML("- a\n1. b", "<ul>\n<li>a</li>\n</ul>\n<ol>\n<li>b</li>\n</ol>\n");
    CHECK_HTML("1. a\n- b", "<ol>\n<li>a</li>\n</ol>\n<ul>\n<li>b</li>\n</ul>\n");
    const std::string nestedSwitch =
        "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n\n<ol>\n<li>c</li>\n</ol>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n  - b\n  1. c", nestedSwitch);
    const std::string nestedSwitchHtml = MarkdownEngine::renderHtml("- a\n  - b\n  1. c");
    CHECK(countNeedle(nestedSwitchHtml, "<ul>") == countNeedle(nestedSwitchHtml, "</ul>"));
    CHECK(countNeedle(nestedSwitchHtml, "<ol>") == countNeedle(nestedSwitchHtml, "</ol>"));
    CHECK(countNeedle(nestedSwitchHtml, "<li>") == countNeedle(nestedSwitchHtml, "</li>"));
    const std::string switchHtml = MarkdownEngine::renderHtml("- a\n1. b");
    CHECK(switchHtml.find("</ul>\n<li>") == std::string::npos);
    CHECK(switchHtml.find("</ol>\n<li>") == std::string::npos);
}

void testListQuoteSetextImage()
{
    const std::string listQuotePara =
        "<ul>\n<li>a\n<blockquote>\n<p>b</p>\n</blockquote>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n> b\n", listQuotePara);
    const std::string listQuoteParaHtml = MarkdownEngine::renderHtml("- a\n> b\n");
    CHECK(countNeedle(listQuoteParaHtml, "<ul>") == countNeedle(listQuoteParaHtml, "</ul>"));
    CHECK(countNeedle(listQuoteParaHtml, "<li>") == countNeedle(listQuoteParaHtml, "</li>"));
    CHECK(countNeedle(listQuoteParaHtml, "<blockquote>") == countNeedle(listQuoteParaHtml, "</blockquote>"));

    const std::string nestedThenQuoteList =
        "<ul>\n<li>a\n<ul>\n<li>b\n<blockquote>\n<ul>\n<li>c</li>\n</ul>\n</blockquote>\n"
        "</li>\n</ul>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n  - b\n> - c", nestedThenQuoteList);

    const std::string listQuoteHr =
        "<ul>\n<li>a\n<blockquote>\n<hr>\n</blockquote>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n> ---\n", listQuoteHr);

    const std::string quoteList =
        "<ul>\n<li>a\n<blockquote>\n<ul>\n<li>b</li>\n</ul>\n</blockquote>\n</li>\n</ul>\n";
    CHECK_HTML("- a\n> - b", quoteList);
    const std::string quoteListHtml = MarkdownEngine::renderHtml("- a\n> - b");
    CHECK(quoteListHtml.find("<blockquote>\n<ul>\n<li>") != std::string::npos);
    CHECK(quoteListHtml.find("<blockquote>\n<li>") == std::string::npos);
    CHECK(quoteListHtml.find("<blockquote><li>") == std::string::npos);
    CHECK_HTML("- a\n> - b\n> - c",
               "<ul>\n<li>a\n<blockquote>\n<ul>\n<li>b</li>\n<li>c</li>\n</ul>\n</blockquote>\n"
               "</li>\n</ul>\n");
    CHECK_HTML("- a\n>\n> - b", quoteList);
    const std::string quoteList2 = MarkdownEngine::renderHtml("- a\n> - b\n> - c");
    const std::string quoteList3 = MarkdownEngine::renderHtml("- a\n>\n> - b");
    CHECK(quoteList2.find("<blockquote>\n<li>") == std::string::npos);
    CHECK(quoteList2.find("<blockquote><li>") == std::string::npos);
    CHECK(quoteList3.find("<blockquote>\n<li>") == std::string::npos);
    CHECK(quoteList3.find("<blockquote><li>") == std::string::npos);

    CHECK_HTML("- a\n---", "<ul>\n<li>a</li>\n</ul>\n<hr>\n");
    CHECK_HTML("* a\n---", "<ul>\n<li>a</li>\n</ul>\n<hr>\n");
    CHECK_HTML("+ a\n---", "<ul>\n<li>a</li>\n</ul>\n<hr>\n");
    CHECK_HTML("1. a\n---", "<ol>\n<li>a</li>\n</ol>\n<hr>\n");
    CHECK_HTML("- [ ] a\n---",
               "<ul>\n<li><input type=\"checkbox\" disabled> a</li>\n</ul>\n<hr>\n");
    CHECK(MarkdownEngine::renderHtml("- a\n---").find("<h2>") == std::string::npos);
    CHECK(MarkdownEngine::renderHtml("1. a\n===").find("<h1>") == std::string::npos);
    CHECK_HTML("1. a\n===", "<ol>\n<li>a<p>===</p>\n</li>\n</ol>\n");
    CHECK_HTML("> - a\n> ---", "<blockquote>\n<ul>\n<li>a</li>\n</ul>\n<hr>\n</blockquote>\n");
    {
        const ScanResult la = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(hasKind(la.spans, SpanKind::ListMarker));
        CHECK(!hasKind(la.spans, SpanKind::Heading));
        const ScanResult hr = MarkdownEngine::scanLine("---", la.outState);
        CHECK(hasKind(hr.spans, SpanKind::ThematicBreak));
        CHECK(!hasKind(hr.spans, SpanKind::Heading));
        CHECK(hr.outState.listDepth() == 0);
        CHECK(hr.outState.contentIndent() == 0);
        CHECK(!hr.outState.listOrdered());
        const ScanResult oa = MarkdownEngine::scanLine("1. a", BlockState::none());
        CHECK(hasKind(oa.spans, SpanKind::ListMarker));
        const ScanResult eq = MarkdownEngine::scanLine("===", oa.outState);
        CHECK(!hasKind(eq.spans, SpanKind::Heading));
        CHECK(!hasKind(eq.spans, SpanKind::ThematicBreak));
    }

    CHECK_HTML("[![alt](https://a)](https://b)", "<p><a href=\"https://b\">alt</a></p>\n");
    CHECK(MarkdownEngine::renderHtml("[![alt](https://a)](https://b)").find("<a href=\"https://b\"><a")
          == std::string::npos);
    CHECK_HTML("![alt](https://a)", "<p><a href=\"https://a\">alt</a></p>\n");
    CHECK_HTML("[[a](https://1)](https://2)", "<p><a href=\"https://2\">a</a></p>\n");
    CHECK(MarkdownEngine::renderHtml("[[a](https://1)](https://2)").find("<a href=\"https://2\"><a")
          == std::string::npos);
    CHECK_HTML("[x [![alt](https://a)](https://b) y](https://c)",
               "<p><a href=\"https://c\">x alt y</a></p>\n");
    const std::string nestImg = MarkdownEngine::renderHtml("[x [![alt](https://a)](https://b) y](https://c)");
    CHECK(countNeedle(nestImg, "<a href=") == 1);
    CHECK(nestImg.find("<a href=\"https://c\"><a") == std::string::npos);

    CHECK_HTML("- a\n  ```\n  hello\n  ```\n- b",
               "<ul>\n<li>a\n<pre><code>hello\n</code></pre>\n</li>\n<li>b</li>\n</ul>\n");
    const std::string fenceInLi = MarkdownEngine::renderHtml("- a\n  ```\n  hello\n  ```\n- b");
    CHECK(countNeedle(fenceInLi, "<ul>") == 1);
    CHECK(countNeedle(fenceInLi, "</ul>") == 1);
    CHECK(fenceInLi.find("<li>a\n<pre><code>hello\n</code></pre>") != std::string::npos);
    CHECK_HTML("> - a\n>   ```\n>   hello\n>   ```\n> - b",
               "<blockquote>\n<ul>\n<li>a\n<pre><code>hello\n</code></pre>\n</li>\n<li>b</li>\n</ul>\n"
               "</blockquote>\n");
    const std::string qFenceInLi = MarkdownEngine::renderHtml("> - a\n>   ```\n>   hello\n>   ```\n> - b");
    CHECK(countNeedle(qFenceInLi, "<ul>") == 1);
    CHECK(qFenceInLi.find("<li>a\n<pre><code>hello\n</code></pre>") != std::string::npos);

    const std::string nestedFenceMd = "- a\n  - b\n    ```\n    z\n    ```\n  - c";
    const std::string nestedFenceHtml = MarkdownEngine::renderHtml(nestedFenceMd);
    CHECK_HTML(nestedFenceMd,
               "<ul>\n<li>a\n<ul>\n<li>b\n<pre><code>z\n</code></pre>\n</li>\n<li>c</li>\n</ul>\n"
               "</li>\n</ul>\n");
    CHECK(nestedFenceHtml.find("<pre><code>z\n</code></pre>") != std::string::npos);
    CHECK(countNeedle(nestedFenceHtml, "<ul>") == countNeedle(nestedFenceHtml, "</ul>"));
    CHECK(countNeedle(nestedFenceHtml, "<li>") == countNeedle(nestedFenceHtml, "</li>"));
    CHECK(nestedFenceHtml.find("<blockquote>\n<li>") == std::string::npos);
    CHECK(nestedFenceHtml.find("<blockquote><li>") == std::string::npos);
    CHECK(nestedFenceHtml.find("</ul>\n<li>") == std::string::npos);
    {
        const ScanResult item = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(item.outState.listDepth() > 0);
        const ScanResult atx = MarkdownEngine::scanLine("  # h", item.outState);
        CHECK(hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.listDepth() > 0);
        const ScanResult fen = MarkdownEngine::scanLine("  ```", item.outState);
        CHECK(hasKind(fen.spans, SpanKind::CodeBlock));
        CHECK(fen.outState.listDepth() > 0);
        const ScanResult nested = MarkdownEngine::scanLine("  - b", item.outState);
        CHECK(nested.outState.listDepth() > 1);
        const ScanResult deepFen = MarkdownEngine::scanLine("    ```", nested.outState);
        CHECK(hasKind(deepFen.spans, SpanKind::CodeBlock));
        CHECK(deepFen.outState.listDepth() > 0);
        const ScanResult col0 = MarkdownEngine::scanLine("```", item.outState);
        CHECK(hasKind(col0.spans, SpanKind::CodeBlock));
        CHECK(col0.outState.listDepth() == 0);
        const ScanResult col0Atx = MarkdownEngine::scanLine("# h", item.outState);
        CHECK(hasKind(col0Atx.spans, SpanKind::Heading));
        CHECK(col0Atx.outState.listDepth() == 0);
    }

    CHECK_HTML("- a\n    ```\nz\n      ```\n- b",
               "<ul>\n<li>a\n<pre><code>z\n  ```\n- b\n</code></pre>\n</li>\n</ul>\n");
    {
        ScanResult s = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("    ```", s.outState);
        CHECK(hasKind(s.spans, SpanKind::CodeBlock));
        CHECK(s.outState.kind() == BlockState::Kind::Fence);
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("z", s.outState);
        CHECK(s.outState.kind() == BlockState::Kind::Fence);
        s = MarkdownEngine::scanLine("      ```", s.outState);
        CHECK(hasKind(s.spans, SpanKind::CodeBlock));
        CHECK(s.outState.kind() == BlockState::Kind::Fence);
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("- b", s.outState);
        CHECK(s.outState.kind() == BlockState::Kind::Fence);
        CHECK(!hasKind(s.spans, SpanKind::ListMarker));
        CHECK_LIST_STATE(s, 1, 2);
    }

    CHECK_HTML("- a\n    ```\nz\n     ```\n- b",
               "<ul>\n<li>a\n<pre><code>z\n</code></pre>\n</li>\n<li>b</li>\n</ul>\n");
    {
        ScanResult s = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("    ```", s.outState);
        CHECK(s.outState.kind() == BlockState::Kind::Fence);
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("z", s.outState);
        s = MarkdownEngine::scanLine("     ```", s.outState);
        CHECK(hasKind(s.spans, SpanKind::CodeBlock));
        CHECK(s.outState.kind() != BlockState::Kind::Fence);
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("- b", s.outState);
        CHECK(hasKind(s.spans, SpanKind::ListMarker));
        CHECK_LIST_STATE(s, 1, 2);
    }

    CHECK_HTML("- a\n # h\n    code",
               "<ul>\n<li>a</li>\n</ul>\n<h1>h</h1>\n<pre><code>code\n</code></pre>\n");
    {
        const ScanResult item = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(item.outState.listDepth() == 1);
        CHECK(item.outState.kind() == BlockState::Kind::Paragraph);
        const ScanResult atx = MarkdownEngine::scanLine(" # h", item.outState);
        CHECK(hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.kind() == BlockState::Kind::Document);
        CHECK(atx.outState.listDepth() == 0);
        const ScanResult code = MarkdownEngine::scanLine("    code", atx.outState);
        CHECK(hasKind(code.spans, SpanKind::CodeBlock));
        CHECK(code.outState.kind() == BlockState::Kind::IndentedCode);
        CHECK(code.outState.listDepth() == 0);
    }

    CHECK_HTML("1. a\n  # h", "<ol>\n<li>a</li>\n</ol>\n<h1>h</h1>\n");
    {
        const ScanResult item = MarkdownEngine::scanLine("1. a", BlockState::none());
        CHECK(item.outState.listDepth() == 1);
        const ScanResult atx = MarkdownEngine::scanLine("  # h", item.outState);
        CHECK(hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.kind() == BlockState::Kind::Document);
        CHECK(atx.outState.listDepth() == 0);
    }

    CHECK_HTML("- a\n ```\nz\n```", "<ul>\n<li>a</li>\n</ul>\n<pre><code>z\n</code></pre>\n");
    {
        const ScanResult item = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(item.outState.listDepth() == 1);
        const ScanResult fen = MarkdownEngine::scanLine(" ```", item.outState);
        CHECK(hasKind(fen.spans, SpanKind::CodeBlock));
        CHECK(fen.outState.kind() == BlockState::Kind::Fence);
        CHECK(fen.outState.listDepth() == 0);
    }

    CHECK_HTML("- a\n  # h", "<ul>\n<li>a\n<h1>h</h1>\n</li>\n</ul>\n");
    {
        const ScanResult item = MarkdownEngine::scanLine("- a", BlockState::none());
        const ScanResult atx = MarkdownEngine::scanLine("  # h", item.outState);
        CHECK(hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.listDepth() == 1);
    }
    CHECK_HTML("1. a\n   # h", "<ol>\n<li>a\n<h1>h</h1>\n</li>\n</ol>\n");
    {
        const ScanResult item = MarkdownEngine::scanLine("1. a", BlockState::none());
        CHECK(item.outState.contentIndent() == 3);
        const ScanResult atx = MarkdownEngine::scanLine("   # h", item.outState);
        CHECK(hasKind(atx.spans, SpanKind::Heading));
        CHECK(atx.outState.listDepth() == 1);
    }

    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        const ScanResult b = MarkdownEngine::scanLine("- b", a.outState);
        CHECK(b.outState.listDepth() == 1);
        const ScanResult c = MarkdownEngine::scanLine("- c", b.outState);
        CHECK(c.outState.listDepth() == 1);
        CHECK(hasKind(c.spans, SpanKind::ListMarker));
    }

    CHECK_HTML("- a\n  - b\n  # h\n    code",
               "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n\n<h1>h</h1>\n<p>    code</p>\n</li>\n</ul>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        const ScanResult b = MarkdownEngine::scanLine("  - b", a.outState);
        CHECK(b.outState.listDepth() == 2);
        const ScanResult h = MarkdownEngine::scanLine("  # h", b.outState);
        CHECK(hasKind(h.spans, SpanKind::Heading));
        CHECK(h.outState.listDepth() == 1);
        CHECK(h.outState.contentIndent() == 2);
        const ScanResult code = MarkdownEngine::scanLine("    code", h.outState);
        CHECK(!hasKind(code.spans, SpanKind::CodeBlock));
        CHECK(code.outState.kind() != BlockState::Kind::IndentedCode);
        CHECK(code.outState.listDepth() == 1);
    }

    CHECK_HTML("- a\n  - b\n   # h",
               "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n\n<h1>h</h1>\n</li>\n</ul>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        const ScanResult b = MarkdownEngine::scanLine("  - b", a.outState);
        CHECK(b.outState.listDepth() == 2);
        const ScanResult h = MarkdownEngine::scanLine("   # h", b.outState);
        CHECK(hasKind(h.spans, SpanKind::Heading));
        CHECK(h.outState.listDepth() == 1);
    }

    CHECK_HTML("- a\n  - b\n # h\n    code",
               "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n</ul>\n<h1>h</h1>\n<pre><code>code\n</code></pre>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        const ScanResult b = MarkdownEngine::scanLine("  - b", a.outState);
        const ScanResult h = MarkdownEngine::scanLine(" # h", b.outState);
        CHECK(hasKind(h.spans, SpanKind::Heading));
        CHECK(h.outState.listDepth() == 0);
        const ScanResult code = MarkdownEngine::scanLine("    code", h.outState);
        CHECK(hasKind(code.spans, SpanKind::CodeBlock));
        CHECK(code.outState.kind() == BlockState::Kind::IndentedCode);
        CHECK(code.outState.listDepth() == 0);
    }

    CHECK_HTML("- a\n   ```\nz\n   ```\n  # h",
               "<ul>\n<li>a\n<pre><code>z\n</code></pre>\n\n<h1>h</h1>\n</li>\n</ul>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        CHECK(a.outState.contentIndent() == 2);
        const ScanResult op = MarkdownEngine::scanLine("   ```", a.outState);
        CHECK(hasKind(op.spans, SpanKind::CodeBlock));
        CHECK(op.outState.kind() == BlockState::Kind::Fence);
        CHECK(op.outState.listDepth() == 1);
        CHECK(op.outState.contentIndent() == 2);
        const ScanResult body = MarkdownEngine::scanLine("z", op.outState);
        CHECK(body.outState.kind() == BlockState::Kind::Fence);
        const ScanResult cl = MarkdownEngine::scanLine("   ```", body.outState);
        CHECK(cl.outState.kind() != BlockState::Kind::Fence);
        CHECK(cl.outState.listDepth() == 1);
        CHECK(cl.outState.contentIndent() == 2);
        const ScanResult h = MarkdownEngine::scanLine("  # h", cl.outState);
        CHECK(hasKind(h.spans, SpanKind::Heading));
        CHECK(h.outState.listDepth() == 1);
    }

    CHECK_HTML("- a\nb\n===\n    code",
               "<ul>\n<li>a<h1>b</h1>\n<p>    code</p>\n</li>\n</ul>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        const ScanResult b = MarkdownEngine::scanLine("b", a.outState);
        CHECK(b.outState.setextCandidate());
        CHECK(b.outState.listDepth() == 1);
        const ScanResult u = MarkdownEngine::scanLine("===", b.outState);
        CHECK(hasKind(u.spans, SpanKind::Heading));
        CHECK(u.outState.listDepth() == 1);
        const ScanResult code = MarkdownEngine::scanLine("    code", u.outState);
        CHECK(!hasKind(code.spans, SpanKind::CodeBlock));
        CHECK(code.outState.kind() != BlockState::Kind::IndentedCode);
        CHECK(code.outState.listDepth() == 1);
    }

    CHECK_HTML("> - a\n>\n>     code",
               "<blockquote>\n<ul>\n<li>a</li>\n</ul>\n<pre><code>code\n</code></pre>\n</blockquote>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("> - a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        CHECK(a.outState.quoteDepth() == 1);
        const ScanResult blank = MarkdownEngine::scanLine(">", a.outState);
        CHECK(blank.outState.listDepth() == 0);
        CHECK(blank.outState.lastBlank());
        CHECK(blank.outState.kind() == BlockState::Kind::Document);
        CHECK(blank.outState.quoteDepth() == 1);
        const ScanResult code = MarkdownEngine::scanLine(">     code", blank.outState);
        CHECK(hasKind(code.spans, SpanKind::CodeBlock));
        CHECK(code.outState.kind() == BlockState::Kind::IndentedCode);
        CHECK(code.outState.listDepth() == 0);
    }

    CHECK_HTML("> - a\n>\n> - b",
               "<blockquote>\n<ul>\n<li>a</li>\n</ul>\n<ul>\n<li>b</li>\n</ul>\n</blockquote>\n");
    {
        const ScanResult a = MarkdownEngine::scanLine("> - a", BlockState::none());
        CHECK(a.outState.listDepth() == 1);
        const ScanResult blank = MarkdownEngine::scanLine(">", a.outState);
        CHECK(blank.outState.listDepth() == 0);
        const ScanResult b = MarkdownEngine::scanLine("> - b", blank.outState);
        CHECK(hasKind(b.spans, SpanKind::ListMarker));
        CHECK(b.outState.listDepth() == 1);
    }

    CHECK_HTML("- a\n  - b\n    - c\n  # h\n  - d",
               "<ul>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c</li>\n</ul>\n</li>\n</ul>\n\n"
               "<h1>h</h1>\n\n<ul>\n<li>d</li>\n</ul>\n</li>\n</ul>\n");
    {
        ScanResult s = MarkdownEngine::scanLine("- a", BlockState::none());
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("  - b", s.outState);
        CHECK_LIST_STATE(s, 2, 4);
        s = MarkdownEngine::scanLine("    - c", s.outState);
        CHECK_LIST_STATE(s, 3, 6);
        s = MarkdownEngine::scanLine("  # h", s.outState);
        CHECK(hasKind(s.spans, SpanKind::Heading));
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine("  - d", s.outState);
        CHECK(hasKind(s.spans, SpanKind::ListMarker));
        CHECK_LIST_STATE(s, 2, 4);
    }

    CHECK_HTML("- a\n  - b\n    - c\n      - d\n  # h",
               "<ul>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c\n<ul>\n<li>d</li>\n</ul>\n</li>\n"
               "</ul>\n</li>\n</ul>\n\n<h1>h</h1>\n</li>\n</ul>\n");
    {
        ScanResult s = MarkdownEngine::scanLine("- a", BlockState::none());
        s = MarkdownEngine::scanLine("  - b", s.outState);
        s = MarkdownEngine::scanLine("    - c", s.outState);
        s = MarkdownEngine::scanLine("      - d", s.outState);
        CHECK_LIST_STATE(s, 4, 8);
        const ScanResult nested = s;
        s = MarkdownEngine::scanLine("  # h", nested.outState);
        CHECK(hasKind(s.spans, SpanKind::Heading));
        CHECK_LIST_STATE(s, 1, 2);
        // ATX allows indent 0..3; indent 4 is a fence opener and pops to
        // depth 2 / ci 4 (the remaining 2-space nested list).
        s = MarkdownEngine::scanLine("    ```", nested.outState);
        CHECK(hasKind(s.spans, SpanKind::CodeBlock));
        CHECK_LIST_STATE(s, 2, 4);
    }

    {
        ScanResult s = MarkdownEngine::scanLine("- a", BlockState::none());
        s = MarkdownEngine::scanLine("# h", s.outState);
        CHECK(hasKind(s.spans, SpanKind::Heading));
        CHECK_LIST_STATE(s, 0, 0);
    }

    CHECK_HTML("> - a\n>   - b\n>     - c\n>   # h",
               "<blockquote>\n<ul>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c</li>\n</ul>\n</li>\n"
               "</ul>\n\n<h1>h</h1>\n</li>\n</ul>\n</blockquote>\n");
    {
        ScanResult s = MarkdownEngine::scanLine("> - a", BlockState::none());
        CHECK_LIST_STATE(s, 1, 2);
        s = MarkdownEngine::scanLine(">   - b", s.outState);
        CHECK_LIST_STATE(s, 2, 4);
        s = MarkdownEngine::scanLine(">     - c", s.outState);
        CHECK_LIST_STATE(s, 3, 6);
        s = MarkdownEngine::scanLine(">   # h", s.outState);
        CHECK(hasKind(s.spans, SpanKind::Heading));
        CHECK_LIST_STATE(s, 1, 2);
    }
}

void testTableColCap()
{
    auto pipeRow = [](int n, std::string_view cell) {
        std::string s;
        s.reserve(static_cast<std::size_t>(n) * (cell.size() + 1));
        for (int i = 0; i < n; ++i) {
            if (i != 0) {
                s += '|';
            }
            s += cell;
        }
        return s;
    };
    const std::string h255 = pipeRow(255, "a");
    const std::string d255 = pipeRow(255, "---");
    const std::string md255 = h255 + "\n" + d255 + "\n";
    const std::string html255 = MarkdownEngine::renderHtml(md255);
    CHECK(html255.find("<table>") != std::string::npos);
    CHECK(html255.find("</table>") != std::string::npos);
    const ScanResult sh255 = MarkdownEngine::scanLine(h255, BlockState::none());
    CHECK(sh255.outState.tableCandidate());
    CHECK(sh255.outState.tableHeaderCols() == 255);
    const ScanResult sd255 = MarkdownEngine::scanLine(d255, sh255.outState);
    CHECK(sd255.outState.inTable());
    CHECK(hasKind(sd255.spans, SpanKind::Table));

    const std::string h256 = pipeRow(256, "a");
    const std::string d256 = pipeRow(256, "---");
    const std::string md256 = h256 + "\n" + d256 + "\n";
    const std::string html256 = MarkdownEngine::renderHtml(md256);
    CHECK(html256.find("<table>") == std::string::npos);
    const ScanResult sh256 = MarkdownEngine::scanLine(h256, BlockState::none());
    CHECK(!sh256.outState.tableCandidate());
    const ScanResult sd256 = MarkdownEngine::scanLine(d256, sh256.outState);
    CHECK(!sd256.outState.inTable());
    CHECK(!hasKind(sd256.spans, SpanKind::Table));

    const std::string h254 = pipeRow(254, "a");
    const std::string d254 = pipeRow(254, "---");
    const std::string md254 = h254 + "\n" + d254 + "\n";
    const std::string html254 = MarkdownEngine::renderHtml(md254);
    CHECK(html254.find("<table>") != std::string::npos);
    const ScanResult sh254 = MarkdownEngine::scanLine(h254, BlockState::none());
    CHECK(sh254.outState.tableCandidate());
    CHECK(sh254.outState.tableHeaderCols() == 254);
    const ScanResult sd254 = MarkdownEngine::scanLine(d254, sh254.outState);
    CHECK(sd254.outState.inTable());

    const std::string h257 = pipeRow(257, "a");
    const std::string d257 = pipeRow(257, "---");
    const std::string md257 = h257 + "\n" + d257 + "\n";
    const std::string html257 = MarkdownEngine::renderHtml(md257);
    CHECK(html257.find("<table>") == std::string::npos);
    const ScanResult sh257 = MarkdownEngine::scanLine(h257, BlockState::none());
    CHECK(!sh257.outState.tableCandidate());
    const ScanResult sd257 = MarkdownEngine::scanLine(d257, sh257.outState);
    CHECK(!sd257.outState.inTable());

    const std::string escMd = "| a \\| b | c |\n| --- | --- |\n| 1 | 2 |\n";
    CHECK_HTML(escMd, "<table>\n<thead>\n<tr>\n<th>a | b</th>\n<th>c</th>\n</tr>\n"
                     "</thead>\n<tbody>\n<tr>\n<td>1</td>\n<td>2</td>\n</tr>\n"
                     "</tbody>\n</table>\n");
    const ScanResult escH = MarkdownEngine::scanLine("| a \\| b | c |", BlockState::none());
    CHECK(escH.outState.tableCandidate());
    CHECK(escH.outState.tableHeaderCols() == 2);
    const ScanResult escD = MarkdownEngine::scanLine("| --- | --- |", escH.outState);
    CHECK(escD.outState.inTable());
    CHECK(hasKind(escD.spans, SpanKind::Table));
}

} // namespace

int main()
{
    testBlockState();
    testGoldens();
    testUtf8();
    testIncremental();
    testPathological();
    testCheckerR1();
    testScanPoolCapAndListSwitch();
    testPerf();
    testListQuoteSetextImage();
    testTableColCap();
    std::cout << "tst_markdown checks=" << g_checks << " fails=" << g_fails << '\n';
    if (g_fails != 0) {
        return 1;
    }
    std::cout << "PASS tst_markdown\n";
    return 0;
}
