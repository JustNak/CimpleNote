#include "InlineScanner.h"
#include "BlockState.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace cimplenote {
namespace {

constexpr std::size_t kMaxTick = 32;

struct TickRun {
    std::uint32_t pos = 0;
    std::uint16_t len = 0;
};

struct Delim {
    std::uint32_t pos = 0;
    std::uint16_t len = 0;
    std::uint16_t orig = 0;
    char ch = 0;
    bool canOpen = false;
    bool canClose = false;
};

struct Atom {
    enum class Kind : std::uint8_t {
        None,
        Escape,
        Code,
        Link,
        Image,
        Autolink,
        HardBreak
    };
    Kind kind = Kind::None;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::uint32_t innerStart = 0;
    std::uint32_t innerEnd = 0;
    std::uint32_t hrefStart = 0;
    std::uint32_t hrefEnd = 0;
};

struct Pair {
    std::uint32_t delimLo = 0;
    std::uint32_t delimHi = 0;
    std::uint32_t innerLo = 0;
    std::uint32_t innerHi = 0;
    SpanKind kind = SpanKind::Emphasis;
};

struct Event {
    std::uint32_t pos = 0;
    std::int16_t order = 0;
    std::int8_t dir = 0; // +1 open, -1 close
    SpanKind kind = SpanKind::Emphasis;
    std::uint32_t hrefLo = 0;
    std::uint32_t hrefHi = 0;
    bool skipDelim = false;
};

bool isWs(char ch) noexcept
{
    return ch == ' ' || ch == '\t';
}

std::uint32_t u32(std::size_t n) noexcept
{
    const std::uint64_t v = static_cast<std::uint64_t>(n);
    return v > 0xffffffffull ? 0xffffffffu : static_cast<std::uint32_t>(v);
}

void pushSpan(std::vector<Span>& out, std::uint32_t base, std::uint32_t start, std::uint32_t end, SpanKind kind)
{
    if (end <= start) {
        return;
    }
    Span s;
    s.start = base + start;
    s.length = end - start;
    s.kind = kind;
    out.push_back(s);
}

char peek(std::string_view s, std::size_t i) noexcept
{
    return i < s.size() ? s[i] : '\n';
}

bool leftFlank(char prev, char next) noexcept
{
    if (isWs(next) || next == '\n') {
        return false;
    }
    if (!asciiPunctuation(next)) {
        return true;
    }
    return isWs(prev) || prev == '\n' || asciiPunctuation(prev);
}

bool rightFlank(char prev, char next) noexcept
{
    if (isWs(prev) || prev == '\n') {
        return false;
    }
    if (!asciiPunctuation(prev)) {
        return true;
    }
    return isWs(next) || next == '\n' || asciiPunctuation(next);
}

bool startsScheme(std::string_view s, std::size_t i) noexcept
{
    auto at = [&](const char* p, std::size_t n) {
        if (i + n > s.size()) {
            return false;
        }
        for (std::size_t k = 0; k < n; ++k) {
            char a = s[i + k];
            const char b = p[k];
            if (a >= 'A' && a <= 'Z') {
                a = static_cast<char>(a - 'A' + 'a');
            }
            if (a != b) {
                return false;
            }
        }
        return true;
    };
    return at("https://", 8) || at("http://", 7) || at("mailto:", 7);
}

std::size_t parseUrl(std::string_view s, std::size_t i, std::size_t& hrefLo, std::size_t& hrefHi) noexcept
{
    const std::size_t n = s.size();
    if (i >= n || s[i] != '(') {
        return 0;
    }
    ++i;
    while (i < n && isWs(s[i])) {
        ++i;
    }
    if (i >= n) {
        return 0;
    }
    const bool angled = s[i] == '<';
    if (angled) {
        ++i;
        hrefLo = i;
        while (i < n && s[i] != '>' && s[i] != '\n') {
            if (s[i] == '\\' && i + 1 < n) {
                i += 2;
                continue;
            }
            ++i;
        }
        if (i >= n || s[i] != '>') {
            return 0;
        }
        hrefHi = i;
        ++i;
    } else {
        hrefLo = i;
        int dest = 1;
        while (i < n) {
            const char ch = s[i];
            if (ch == '(') {
                ++dest;
            } else if (ch == ')') {
                --dest;
                if (dest == 0) {
                    break;
                }
            } else if (isWs(ch)) {
                break;
            } else if (ch == '\\' && i + 1 < n) {
                i += 2;
                continue;
            }
            ++i;
        }
        hrefHi = i;
    }
    while (i < n && isWs(s[i])) {
        ++i;
    }
    if (i < n && (s[i] == '"' || s[i] == '\'' || s[i] == '(')) {
        const char q = s[i] == '(' ? ')' : s[i];
        ++i;
        while (i < n && s[i] != q) {
            if (s[i] == '\\' && i + 1 < n) {
                i += 2;
                continue;
            }
            ++i;
        }
        if (i >= n || s[i] != q) {
            return 0;
        }
        ++i;
        while (i < n && isWs(s[i])) {
            ++i;
        }
    }
    if (i >= n || s[i] != ')') {
        return 0;
    }
    return i + 1;
}

void collectAtoms(std::string_view s, std::vector<TickRun>& ticks, std::vector<Atom>& atoms,
                  std::vector<char>& taken)
{
    const std::size_t n = s.size();
    ticks.clear();
    atoms.clear();
    if (n >= 2 && s[n - 1] == ' ' && s[n - 2] == ' ') {
        Atom a;
        a.kind = Atom::Kind::HardBreak;
        a.start = u32(n - 2);
        a.end = u32(n);
        atoms.push_back(a);
        taken[n - 2] = 1;
        taken[n - 1] = 1;
    }
    std::size_t openAt = n;
    bool image = false;
    std::size_t i = 0;
    while (i < n) {
        if (taken[i] != 0) {
            ++i;
            continue;
        }
        const char ch = s[i];
        if (ch == '\\') {
            if (i + 1 == n) {
                Atom a;
                a.kind = Atom::Kind::HardBreak;
                a.start = u32(i);
                a.end = u32(n);
                atoms.push_back(a);
                taken[i] = 1;
                break;
            }
            if (asciiEscapable(s[i + 1]) && taken[i + 1] == 0) {
                Atom a;
                a.kind = Atom::Kind::Escape;
                a.start = u32(i);
                a.end = u32(i + 2);
                a.innerStart = u32(i + 1);
                a.innerEnd = u32(i + 2);
                atoms.push_back(a);
                taken[i] = 1;
                taken[i + 1] = 1;
                i += 2;
                continue;
            }
            ++i;
            continue;
        }
        if (ch == '`') {
            const std::size_t start = i;
            while (i < n && s[i] == '`') {
                ++i;
            }
            TickRun r;
            r.pos = u32(start);
            const std::size_t len = i - start;
            r.len = static_cast<std::uint16_t>(len > 0xffffu ? 0xffffu : len);
            ticks.push_back(r);
            continue;
        }
        if (ch == '<' && startsScheme(s, i + 1)) {
            std::size_t j = i + 1;
            while (j < n && s[j] != '>' && s[j] != '<' && !isWs(s[j])) {
                ++j;
            }
            if (j < n && s[j] == '>') {
                Atom a;
                a.kind = Atom::Kind::Autolink;
                a.start = u32(i);
                a.end = u32(j + 1);
                a.innerStart = u32(i + 1);
                a.innerEnd = u32(j);
                a.hrefStart = a.innerStart;
                a.hrefEnd = a.innerEnd;
                atoms.push_back(a);
                for (std::size_t p = i; p <= j; ++p) {
                    taken[p] = 1;
                }
                i = j + 1;
                continue;
            }
        }
        if (ch == '!' && i + 1 < n && s[i + 1] == '[' && taken[i + 1] == 0) {
            openAt = i;
            image = true;
            i += 2;
            continue;
        }
        if (ch == '[') {
            openAt = i;
            image = false;
            ++i;
            continue;
        }
        if (ch == ']' && openAt < n && i + 1 < n && s[i + 1] == '(' && taken[openAt] == 0) {
            std::size_t hrefLo = 0;
            std::size_t hrefHi = 0;
            const std::size_t after = parseUrl(s, i + 1, hrefLo, hrefHi);
            if (after != 0) {
                bool blocked = false;
                for (std::size_t p = openAt; p < after; ++p) {
                    if (taken[p] != 0) {
                        blocked = true;
                        break;
                    }
                }
                if (!blocked) {
                    const std::size_t textOpen = image ? openAt + 1 : openAt;
                    Atom a;
                    a.kind = image ? Atom::Kind::Image : Atom::Kind::Link;
                    a.start = u32(openAt);
                    a.end = u32(after);
                    a.innerStart = u32(textOpen + 1);
                    a.innerEnd = u32(i);
                    a.hrefStart = u32(hrefLo);
                    a.hrefEnd = u32(hrefHi);
                    atoms.push_back(a);
                    for (std::size_t p = openAt; p < after; ++p) {
                        taken[p] = 1;
                    }
                    i = after;
                    openAt = n;
                    continue;
                }
            }
            openAt = n;
        }
        ++i;
    }
}

void matchCodeAtoms(std::string_view s, const std::vector<TickRun>& runs, std::vector<Atom>& atoms,
                    std::vector<char>& taken, std::vector<int>& nextSame)
{
    const int rc = static_cast<int>(runs.size());
    std::array<int, kMaxTick + 1> nextOf{};
    nextOf.fill(-1);
    nextSame.assign(runs.size(), -1);
    for (int i = rc - 1; i >= 0; --i) {
        int len = static_cast<int>(runs[static_cast<std::size_t>(i)].len);
        if (len > static_cast<int>(kMaxTick)) {
            len = static_cast<int>(kMaxTick);
        }
        nextSame[static_cast<std::size_t>(i)] = nextOf[static_cast<std::size_t>(len)];
        nextOf[static_cast<std::size_t>(len)] = i;
    }
    for (int i = 0; i < rc; ++i) {
        const TickRun& open = runs[static_cast<std::size_t>(i)];
        if (taken[open.pos] != 0) {
            continue;
        }
        int nxt = nextSame[static_cast<std::size_t>(i)];
        while (nxt >= 0) {
            const TickRun& close = runs[static_cast<std::size_t>(nxt)];
            if (taken[close.pos] == 0) {
                Atom a;
                a.kind = Atom::Kind::Code;
                a.start = open.pos;
                a.end = close.pos + close.len;
                a.innerStart = open.pos + open.len;
                a.innerEnd = close.pos;
                if (a.innerEnd > a.innerStart && s[a.innerStart] == ' ' && s[a.innerEnd - 1] == ' '
                    && a.innerEnd - a.innerStart >= 3) {
                    ++a.innerStart;
                    --a.innerEnd;
                }
                atoms.push_back(a);
                for (std::uint32_t p = a.start; p < a.end; ++p) {
                    taken[p] = 1;
                }
                break;
            }
            nxt = nextSame[static_cast<std::size_t>(nxt)];
        }
    }
}

void collectDelims(std::string_view s, const std::vector<char>& taken, std::vector<Delim>& delims)
{
    delims.clear();
    const std::size_t n = s.size();
    std::size_t i = 0;
    while (i < n) {
        if (taken[i] != 0) {
            ++i;
            continue;
        }
        const char ch = s[i];
        if (ch != '*' && ch != '_' && ch != '~') {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while (i < n && s[i] == ch && taken[i] == 0) {
            ++i;
        }
        const std::size_t len = i - start;
        if (ch == '~' && len < 2) {
            continue;
        }
        const char prev = start == 0 ? '\n' : s[start - 1];
        const char next = peek(s, i);
        bool canOpen = leftFlank(prev, next);
        bool canClose = rightFlank(prev, next);
        if (ch == '_') {
            const bool openOk = canOpen && (!canClose || asciiPunctuation(prev));
            const bool closeOk = canClose && (!canOpen || asciiPunctuation(next));
            canOpen = openOk;
            canClose = closeOk;
        }
        if (ch == '~') {
            canOpen = canOpen && len >= 2;
            canClose = canClose && len >= 2;
        }
        if (!canOpen && !canClose) {
            continue;
        }
        Delim d;
        d.pos = u32(start);
        d.len = static_cast<std::uint16_t>(len > 0xffffu ? 0xffffu : len);
        d.orig = d.len;
        d.ch = ch;
        d.canOpen = canOpen;
        d.canClose = canClose;
        delims.push_back(d);
    }
}

void matchEmphasis(std::vector<Delim>& delims, std::vector<Pair>& pairs, std::vector<int>& stack)
{
    pairs.clear();
    stack.clear();
    for (int ci = 0; ci < static_cast<int>(delims.size()); ++ci) {
        Delim& c = delims[static_cast<std::size_t>(ci)];
        if (!c.canClose || c.len == 0) {
            if (c.canOpen && c.len > 0) {
                stack.push_back(ci);
            }
            continue;
        }
        int found = -1;
        int foundAt = -1;
        for (int s = static_cast<int>(stack.size()) - 1; s >= 0; --s) {
            const int oi = stack[static_cast<std::size_t>(s)];
            const Delim& o = delims[static_cast<std::size_t>(oi)];
            if (o.ch != c.ch || o.len == 0) {
                continue;
            }
            if ((o.canOpen && o.canClose) || (c.canOpen && c.canClose)) {
                const int sum = static_cast<int>(o.orig) + static_cast<int>(c.orig);
                if (sum % 3 == 0
                    && (static_cast<int>(o.orig) % 3 != 0 || static_cast<int>(c.orig) % 3 != 0)) {
                    continue;
                }
            }
            found = oi;
            foundAt = s;
            break;
        }
        if (found < 0) {
            if (c.canOpen && c.len > 0) {
                stack.push_back(ci);
            }
            continue;
        }
        Delim& o = delims[static_cast<std::size_t>(found)];
        int use = 1;
        if (c.ch == '~') {
            use = 2;
            if (o.len < 2 || c.len < 2) {
                if (c.canOpen && c.len > 0) {
                    stack.push_back(ci);
                }
                continue;
            }
        } else if (o.len >= 2 && c.len >= 2) {
            use = 2;
        }
        const std::uint32_t innerLo = o.pos + o.len;
        const std::uint32_t innerHi = c.pos + (c.orig - c.len);
        Pair p;
        p.innerLo = innerLo;
        p.innerHi = innerHi;
        p.delimLo = innerLo - static_cast<std::uint32_t>(use);
        p.delimHi = innerHi + static_cast<std::uint32_t>(use);
        if (c.ch == '~') {
            p.kind = SpanKind::Strikethrough;
        } else if (use == 2) {
            p.kind = SpanKind::Strong;
        } else {
            p.kind = SpanKind::Emphasis;
        }
        pairs.push_back(p);
        o.len = static_cast<std::uint16_t>(static_cast<int>(o.len) - use);
        c.len = static_cast<std::uint16_t>(static_cast<int>(c.len) - use);
        stack.resize(static_cast<std::size_t>(foundAt));
        if (o.len > 0 && o.canOpen) {
            stack.push_back(found);
        }
        if (c.len > 0) {
            --ci;
        }
    }
}

struct ScanData {
    std::vector<TickRun> ticks;
    std::vector<Atom> atoms;
    std::vector<Delim> delims;
    std::vector<Pair> pairs;
    std::vector<char> taken;
    std::vector<Event> events;
    std::vector<int> work;
};

bool hasMarkup(std::string_view s) noexcept
{
    const std::size_t n = s.size();
    if (n >= 2 && s[n - 1] == ' ' && s[n - 2] == ' ') {
        return true;
    }
    for (char ch : s) {
        switch (ch) {
        case '*':
        case '_':
        case '~':
        case '`':
        case '[':
        case '!':
        case '<':
        case '\\':
        case ']':
            return true;
        default:
            break;
        }
    }
    return false;
}

ScanData& scanPool(int depth)
{
    thread_local ScanData pool[4];
    if (depth < 0) {
        depth = 0;
    }
    if (depth > 3) {
        depth = 3;
    }
    return pool[depth];
}

void prepare(std::string_view s, ScanData& d)
{
    const std::size_t n = s.size();
    d.taken.assign(n, 0);
    d.delims.clear();
    d.pairs.clear();
    d.events.clear();
    collectAtoms(s, d.ticks, d.atoms, d.taken);
    if (!d.ticks.empty()) {
        matchCodeAtoms(s, d.ticks, d.atoms, d.taken, d.work);
    }
    collectDelims(s, d.taken, d.delims);
    if (!d.delims.empty()) {
        matchEmphasis(d.delims, d.pairs, d.work);
    } else {
        d.pairs.clear();
    }
    for (const Pair& p : d.pairs) {
        for (std::uint32_t i = p.delimLo; i < p.innerLo; ++i) {
            d.taken[i] = 2;
        }
        for (std::uint32_t i = p.innerHi; i < p.delimHi; ++i) {
            d.taken[i] = 2;
        }
    }
}

const char* openTag(SpanKind k) noexcept
{
    switch (k) {
    case SpanKind::Emphasis:
        return "<em>";
    case SpanKind::Strong:
        return "<strong>";
    case SpanKind::Strikethrough:
        return "<del>";
    default:
        return "";
    }
}

const char* closeTag(SpanKind k) noexcept
{
    switch (k) {
    case SpanKind::Emphasis:
        return "</em>";
    case SpanKind::Strong:
        return "</strong>";
    case SpanKind::Strikethrough:
        return "</del>";
    default:
        return "";
    }
}

bool eventLess(const Event& a, const Event& b) noexcept
{
    if (a.pos != b.pos) {
        return a.pos < b.pos;
    }
    if (a.dir != b.dir) {
        return a.dir < b.dir; // closes before opens
    }
    if (a.dir < 0) {
        return a.order < b.order; // shorter first when closing
    }
    return a.order > b.order; // longer first when opening
}

void buildEvents(const ScanData& d, std::vector<Event>& ev)
{
    ev.clear();
    int seq = 0;
    for (const Pair& p : d.pairs) {
        Event o;
        o.pos = p.innerLo;
        o.order = static_cast<std::int16_t>(p.delimHi - p.delimLo);
        o.dir = 1;
        o.kind = p.kind;
        ev.push_back(o);
        Event c;
        c.pos = p.innerHi;
        c.order = o.order;
        c.dir = -1;
        c.kind = p.kind;
        ev.push_back(c);
        ++seq;
        (void)seq;
    }
    if (ev.size() > 1) {
        std::sort(ev.begin(), ev.end(), eventLess);
    }
}

void scanHtml(std::string& out, std::string_view text, int depth);

void flushEvents(std::string& out, const std::vector<Event>& ev, std::size_t& ei, std::uint32_t pos)
{
    while (ei < ev.size() && ev[ei].pos <= pos) {
        const Event& e = ev[ei];
        if (e.dir < 0) {
            out += closeTag(e.kind);
        } else {
            out += openTag(e.kind);
        }
        ++ei;
    }
}

void scanHtml(std::string& out, std::string_view text, int depth)
{
    if (text.empty()) {
        return;
    }
    if (!hasMarkup(text)) {
        InlineScanner::appendEscaped(out, text);
        return;
    }
    ScanData& d = scanPool(depth);
    prepare(text, d);
    if (!d.pairs.empty()) {
        buildEvents(d, d.events);
    } else {
        d.events.clear();
    }
    if (d.atoms.size() > 1) {
        std::sort(d.atoms.begin(), d.atoms.end(),
                  [](const Atom& a, const Atom& b) { return a.start < b.start; });
    }
    const std::size_t n = text.size();
    std::size_t ei = 0;
    std::size_t ai = 0;
    std::size_t i = 0;
    while (i < n) {
        flushEvents(out, d.events, ei, u32(i));
        if (ai < d.atoms.size() && d.atoms[ai].start == i) {
            const Atom a = d.atoms[ai]; // copy: nested scanHtml reuses a deeper pool, not this atom list
            ++ai;
            switch (a.kind) {
            case Atom::Kind::Escape:
                InlineScanner::appendEscaped(out, text.substr(a.innerStart, a.innerEnd - a.innerStart));
                break;
            case Atom::Kind::HardBreak:
                out += "<br>";
                break;
            case Atom::Kind::Code:
                out += "<code>";
                InlineScanner::appendEscaped(out, text.substr(a.innerStart, a.innerEnd - a.innerStart));
                out += "</code>";
                break;
            case Atom::Kind::Autolink:
                out += "<a href=\"";
                InlineScanner::appendEscaped(out, text.substr(a.hrefStart, a.hrefEnd - a.hrefStart));
                out += "\">";
                InlineScanner::appendEscaped(out, text.substr(a.innerStart, a.innerEnd - a.innerStart));
                out += "</a>";
                break;
            case Atom::Kind::Link:
            case Atom::Kind::Image:
                out += "<a href=\"";
                InlineScanner::appendEscaped(out, text.substr(a.hrefStart, a.hrefEnd - a.hrefStart));
                out += "\">";
                scanHtml(out, text.substr(a.innerStart, a.innerEnd - a.innerStart), depth + 1);
                out += "</a>";
                break;
            case Atom::Kind::None:
                break;
            }
            i = a.end;
            continue;
        }
        if (d.taken[i] == 2) {
            ++i;
            continue;
        }
        std::size_t j = i + 1;
        while (j < n && d.taken[j] == 0) {
            ++j;
        }
        InlineScanner::appendEscaped(out, text.substr(i, j - i));
        i = j;
    }
    flushEvents(out, d.events, ei, u32(n));
}

} // namespace

void InlineScanner::appendEscaped(std::string& out, std::string_view text)
{
    const std::size_t n = text.size();
    if (n == 0) {
        return;
    }
    if (text.find_first_of("&<>\"'") == std::string_view::npos) {
        out.append(text.data(), n);
        return;
    }
    std::size_t i = 0;
    while (i < n) {
        std::size_t j = i;
        while (j < n) {
            const char ch = text[j];
            if (ch == '&' || ch == '<' || ch == '>' || ch == '"' || ch == '\'') {
                break;
            }
            ++j;
        }
        out.append(text.data() + i, j - i);
        if (j == n) {
            break;
        }
        switch (text[j]) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        default:
            out += "&apos;";
            break;
        }
        i = j + 1;
    }
}

void InlineScanner::appendHtml(std::string& out, std::string_view text)
{
    scanHtml(out, text, 0);
}

void InlineScanner::appendSpans(std::vector<Span>& out, std::string_view text, std::uint32_t base)
{
    if (text.empty()) {
        return;
    }
    thread_local ScanData d;
    prepare(text, d);
    for (const Atom& a : d.atoms) {
        switch (a.kind) {
        case Atom::Kind::Escape:
            pushSpan(out, base, a.start, a.end, SpanKind::Escape);
            break;
        case Atom::Kind::HardBreak:
            pushSpan(out, base, a.start, a.end, SpanKind::HardBreak);
            break;
        case Atom::Kind::Code:
            pushSpan(out, base, a.start, a.end, SpanKind::InlineCode);
            break;
        case Atom::Kind::Autolink:
        case Atom::Kind::Link:
            pushSpan(out, base, a.start, a.end, SpanKind::Link);
            break;
        case Atom::Kind::Image:
            pushSpan(out, base, a.start, a.end, SpanKind::Image);
            break;
        case Atom::Kind::None:
            break;
        }
    }
    for (const Pair& p : d.pairs) {
        pushSpan(out, base, p.delimLo, p.delimHi, p.kind);
    }
}

} // namespace cimplenote
