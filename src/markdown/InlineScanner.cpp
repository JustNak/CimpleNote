#include "InlineScanner.h"
#include "BlockState.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <utility>

namespace cimplenote {
namespace {

constexpr std::array<std::uint8_t, 256> makeHtmlSpecial() noexcept
{
    std::array<std::uint8_t, 256> t{};
    t[static_cast<unsigned char>('&')] = 1;
    t[static_cast<unsigned char>('<')] = 2;
    t[static_cast<unsigned char>('>')] = 3;
    t[static_cast<unsigned char>('"')] = 4;
    t[static_cast<unsigned char>('\'')] = 5;
    return t;
}

constexpr std::array<std::uint8_t, 256> makeInlineMark() noexcept
{
    std::array<std::uint8_t, 256> t{};
    t[static_cast<unsigned char>('*')] = 1;
    t[static_cast<unsigned char>('_')] = 1;
    t[static_cast<unsigned char>('~')] = 1;
    t[static_cast<unsigned char>('`')] = 1;
    t[static_cast<unsigned char>('[')] = 1;
    t[static_cast<unsigned char>(']')] = 1;
    t[static_cast<unsigned char>('!')] = 1;
    t[static_cast<unsigned char>('<')] = 1;
    t[static_cast<unsigned char>('\\')] = 1;
    return t;
}

constexpr std::array<std::uint8_t, 256> makeOtherMark() noexcept
{
    std::array<std::uint8_t, 256> t{};
    t[static_cast<unsigned char>('\\')] = 1;
    t[static_cast<unsigned char>('<')] = 1;
    t[static_cast<unsigned char>('!')] = 1;
    t[static_cast<unsigned char>('[')] = 1;
    t[static_cast<unsigned char>(']')] = 1;
    return t;
}

constexpr std::array<std::uint8_t, 256> makeDelimMark() noexcept
{
    std::array<std::uint8_t, 256> t{};
    t[static_cast<unsigned char>('*')] = 1;
    t[static_cast<unsigned char>('_')] = 1;
    t[static_cast<unsigned char>('~')] = 1;
    return t;
}

alignas(64) constexpr std::array<std::uint8_t, 256> kSpecial = makeHtmlSpecial();
alignas(64) constexpr std::array<std::uint8_t, 256> kInlineMark = makeInlineMark();
alignas(64) constexpr std::array<std::uint8_t, 256> kOtherMark = makeOtherMark();
alignas(64) constexpr std::array<std::uint8_t, 256> kDelimMark = makeDelimMark();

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

std::uint32_t findUnmarked(std::vector<char>& taken, std::vector<std::uint32_t>& skip, std::uint32_t i) noexcept
{
    const std::uint32_t n = u32(taken.size());
    std::uint32_t j = i;
    while (j < n && taken[j] != 0) {
        std::uint32_t n2 = skip[j];
        if (n2 <= j) {
            n2 = j + 1;
        }
        j = n2;
    }
    while (i < j) {
        std::uint32_t n2 = skip[i];
        if (n2 <= i) {
            n2 = i + 1;
        }
        skip[i] = j;
        i = n2;
    }
    return j;
}

void hideTaken(std::vector<char>& taken, std::vector<std::uint32_t>& skip, std::size_t lo, std::size_t hi) noexcept
{
    const std::size_t n = taken.size();
    if (lo >= hi || lo >= n) {
        return;
    }
    if (hi > n) {
        hi = n;
    }
    std::uint32_t i = findUnmarked(taken, skip, u32(lo));
    while (i < hi) {
        std::uint32_t j = i + 1;
        while (j < hi && taken[j] == 0) {
            ++j;
        }
        std::memset(taken.data() + i, 1, static_cast<std::size_t>(j - i));
        const std::uint32_t dest = j >= hi ? u32(hi) : findUnmarked(taken, skip, j);
        for (std::uint32_t k = i; k < j; ++k) {
            skip[k] = dest > k ? dest : k + 1;
        }
        if (dest <= i) {
            break;
        }
        i = dest;
    }
}

void collectTicks(std::string_view s, std::vector<TickRun>& ticks, const std::vector<char>& taken)
{
    ticks.clear();
    const char* const p = s.data();
    const std::size_t n = s.size();
    std::size_t i = 0;
    while (i < n) {
        const char* hit = static_cast<const char*>(std::memchr(p + i, '`', n - i));
        if (hit == nullptr) {
            break;
        }
        i = static_cast<std::size_t>(hit - p);
        if (taken[i] != 0) {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while (i < n && p[i] == '`') {
            ++i;
        }
        TickRun r;
        r.pos = u32(start);
        const std::size_t len = i - start;
        r.len = static_cast<std::uint16_t>(len > 0xffffu ? 0xffffu : len);
        ticks.push_back(r);
    }
}

void matchCodeAtoms(std::string_view s, const std::vector<TickRun>& runs, std::vector<Atom>& atoms,
                    std::vector<char>& taken, std::vector<std::uint32_t>& skip, std::vector<int>& nextSame,
                    std::vector<int>& nextOf)
{
    const int rc = static_cast<int>(runs.size());
    int maxLen = 0;
    for (const TickRun& r : runs) {
        if (static_cast<int>(r.len) > maxLen) {
            maxLen = static_cast<int>(r.len);
        }
    }
    nextOf.assign(static_cast<std::size_t>(maxLen) + 1, -1);
    nextSame.assign(runs.size(), -1);
    for (int i = rc - 1; i >= 0; --i) {
        const int len = static_cast<int>(runs[static_cast<std::size_t>(i)].len);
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
                hideTaken(taken, skip, a.start, a.end);
                break;
            }
            nxt = nextSame[static_cast<std::size_t>(nxt)];
        }
    }
}

void collectOtherAtoms(std::string_view s, std::vector<Atom>& atoms, std::vector<char>& taken,
                       std::vector<std::uint32_t>& skip, std::vector<std::uint32_t>& brPos,
                       std::vector<char>& brImg)
{
    const std::size_t n = s.size();
    brPos.clear();
    brImg.clear();
    if (n >= 2 && s[n - 1] == ' ' && s[n - 2] == ' ' && taken[n - 1] == 0 && taken[n - 2] == 0) {
        Atom a;
        a.kind = Atom::Kind::HardBreak;
        a.start = u32(n - 2);
        a.end = u32(n);
        atoms.push_back(a);
        taken[n - 2] = 1;
        taken[n - 1] = 1;
    }
    std::size_t i = 0;
    const auto* up = reinterpret_cast<const unsigned char*>(s.data());
    while (i < n) {
        while (i < n && taken[i] != 0) {
            ++i;
        }
        while (i < n && taken[i] == 0 && kOtherMark[up[i]] == 0) {
            ++i;
        }
        if (i >= n) {
            break;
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
                hideTaken(taken, skip, i, j + 1);
                i = j + 1;
                continue;
            }
        }
        if (ch == '!' && i + 1 < n && s[i + 1] == '[' && taken[i + 1] == 0) {
            brPos.push_back(u32(i));
            brImg.push_back(1);
            i += 2;
            continue;
        }
        if (ch == '[') {
            brPos.push_back(u32(i));
            brImg.push_back(0);
            ++i;
            continue;
        }
        if (ch == ']' && !brPos.empty()) {
            const std::uint32_t openAt = brPos.back();
            const bool image = brImg.back() != 0;
            brPos.pop_back();
            brImg.pop_back();
            if (taken[openAt] == 0 && i + 1 < n && s[i + 1] == '(') {
                std::size_t hrefLo = 0;
                std::size_t hrefHi = 0;
                const std::size_t after = parseUrl(s, i + 1, hrefLo, hrefHi);
                if (after != 0) {
                    const std::size_t textOpen = image ? static_cast<std::size_t>(openAt) + 1
                                                       : static_cast<std::size_t>(openAt);
                    Atom a;
                    a.kind = image ? Atom::Kind::Image : Atom::Kind::Link;
                    a.start = openAt;
                    a.end = u32(after);
                    a.innerStart = u32(textOpen + 1);
                    a.innerEnd = u32(i);
                    a.hrefStart = u32(hrefLo);
                    a.hrefEnd = u32(hrefHi);
                    hideTaken(taken, skip, openAt, after);
                    while (!atoms.empty() && atoms.back().start >= openAt && atoms.back().end <= after) {
                        atoms.pop_back();
                    }
                    atoms.push_back(a);
                    while (!brPos.empty() && brPos.back() >= openAt) {
                        brPos.pop_back();
                        brImg.pop_back();
                    }
                    i = after;
                    continue;
                }
            }
            ++i;
            continue;
        }
        ++i;
    }
}

void collectDelims(std::string_view s, const std::vector<char>& taken, std::vector<Delim>& delims)
{
    delims.clear();
    const std::size_t n = s.size();
    const auto* up = reinterpret_cast<const unsigned char*>(s.data());
    std::size_t i = 0;
    while (i < n) {
        while (i < n && taken[i] != 0) {
            ++i;
        }
        while (i < n && taken[i] == 0 && kDelimMark[up[i]] == 0) {
            ++i;
        }
        if (i >= n) {
            break;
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
    std::vector<std::uint32_t> skip;
    std::vector<Event> events;
    std::vector<int> work;
    std::vector<int> nextOf;
    std::vector<std::uint32_t> brPos;
    std::vector<char> brImg;
};

bool hasMarkup(std::string_view s) noexcept
{
    const std::size_t n = s.size();
    if (n >= 2 && s[n - 1] == ' ' && s[n - 2] == ' ') {
        return true;
    }
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    for (std::size_t i = 0; i < n; ++i) {
        if (kInlineMark[p[i]] != 0) {
            return true;
        }
    }
    return false;
}

// Eight thread-local slots. Active frames use pool[0]..pool[kMaxScanDepth-1]
// only. scanHtml / appendSpansAt refuse depth >= kMaxScanDepth so two frames
// never share a ScanData (clamping onto pool[7] aliased depth 7 with 8).
constexpr int kScanPoolSize = 8;
constexpr int kMaxScanDepth = 7;

ScanData& scanPool(int depth)
{
    thread_local ScanData pool[kScanPoolSize];
    thread_local ScanData overflow;
    if (depth < 0 || depth >= kMaxScanDepth) {
        assert(depth >= 0 && depth < kMaxScanDepth);
        return overflow;
    }
    return pool[depth];
}

void prepare(std::string_view s, ScanData& d)
{
    const std::size_t n = s.size();
    d.taken.assign(n, 0);
    d.skip.assign(n + 1, 0);
    d.atoms.clear();
    d.delims.clear();
    d.pairs.clear();
    d.events.clear();
    collectTicks(s, d.ticks, d.taken);
    if (!d.ticks.empty()) {
        matchCodeAtoms(s, d.ticks, d.atoms, d.taken, d.skip, d.work, d.nextOf);
    }
    collectOtherAtoms(s, d.atoms, d.taken, d.skip, d.brPos, d.brImg);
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

void scanHtml(std::string& out, std::string_view text, int depth, bool inLink);

void flushEvents(std::string& out, const Event* ev, std::size_t nEv, std::size_t& ei, std::uint32_t pos)
{
    while (ei < nEv && ev[ei].pos <= pos) {
        const Event& e = ev[ei];
        if (e.dir < 0) {
            out += closeTag(e.kind);
        } else {
            out += openTag(e.kind);
        }
        ++ei;
    }
}

void flushEvents(std::string& out, const std::vector<Event>& ev, std::size_t& ei, std::uint32_t pos)
{
    flushEvents(out, ev.data(), ev.size(), ei, pos);
}

void emitOneAtom(std::string& out, std::string_view text, const Atom& a, int depth, bool inLink)
{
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
    case Atom::Kind::Autolink: {
        const std::string_view href = text.substr(a.hrefStart, a.hrefEnd - a.hrefStart);
        if (!hrefIsSafe(href)) {
            InlineScanner::appendEscaped(out, text.substr(a.start, a.end - a.start));
            break;
        }
        if (inLink) {
            InlineScanner::appendEscaped(out, text.substr(a.innerStart, a.innerEnd - a.innerStart));
            break;
        }
        out += "<a href=\"";
        InlineScanner::appendEscaped(out, href);
        out += "\">";
        InlineScanner::appendEscaped(out, text.substr(a.innerStart, a.innerEnd - a.innerStart));
        out += "</a>";
        break;
    }
    case Atom::Kind::Link:
    case Atom::Kind::Image: {
        const std::string_view href = text.substr(a.hrefStart, a.hrefEnd - a.hrefStart);
        const std::string_view inner = text.substr(a.innerStart, a.innerEnd - a.innerStart);
        if (!hrefIsSafe(href)) {
            InlineScanner::appendEscaped(out, text.substr(a.start, a.end - a.start));
            break;
        }
        if (inLink && a.kind == Atom::Kind::Image) {
            InlineScanner::appendEscaped(out, inner);
            break;
        }
        out += "<a href=\"";
        InlineScanner::appendEscaped(out, href);
        out += "\">";
        scanHtml(out, inner, depth + 1, true);
        out += "</a>";
        break;
    }
    case Atom::Kind::None:
        break;
    }
}

void scanHtml(std::string& out, std::string_view text, int depth, bool inLink)
{
    if (depth >= kMaxScanDepth) {
        InlineScanner::appendEscaped(out, text);
        return;
    }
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
        while (ai < d.atoms.size() && d.atoms[ai].start < i) {
            ++ai;
        }
        if (ai < d.atoms.size() && d.atoms[ai].start == i) {
            const Atom a = d.atoms[ai]; // copy: nested scanHtml reuses a deeper pool, not this atom list
            ++ai;
            emitOneAtom(out, text, a, depth, inLink);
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
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    std::size_t i = 0;
    while (i < n) {
        std::size_t j = i;
        while (j < n && kSpecial[p[j]] == 0) {
            ++j;
        }
        out.append(text.data() + i, j - i);
        if (j == n) {
            break;
        }
        switch (kSpecial[p[j]]) {
        case 1:
            out += "&amp;";
            break;
        case 2:
            out += "&lt;";
            break;
        case 3:
            out += "&gt;";
            break;
        case 4:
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
    scanHtml(out, text, 0, false);
}

static void appendSpansAt(std::vector<Span>& out, std::string_view text, std::uint32_t base, int depth)
{
    if (depth >= kMaxScanDepth) {
        return;
    }
    if (text.empty()) {
        return;
    }
    ScanData& d = scanPool(depth);
    prepare(text, d);
    std::vector<Atom> atoms = d.atoms;
    const std::vector<Pair> pairs = d.pairs;
    if (atoms.size() > 1) {
        std::sort(atoms.begin(), atoms.end(),
                  [](const Atom& a, const Atom& b) { return a.start < b.start; });
    }
    std::uint32_t skipTo = 0;
    for (const Atom& a : atoms) {
        if (a.start < skipTo) {
            continue;
        }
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
            pushSpan(out, base, a.start, a.end, SpanKind::Link);
            break;
        case Atom::Kind::Link:
            pushSpan(out, base, a.start, a.end, SpanKind::Link);
            if (a.innerEnd > a.innerStart) {
                appendSpansAt(out, text.substr(a.innerStart, a.innerEnd - a.innerStart),
                              base + a.innerStart, depth + 1);
            }
            break;
        case Atom::Kind::Image:
            pushSpan(out, base, a.start, a.end, SpanKind::Image);
            if (a.innerEnd > a.innerStart) {
                appendSpansAt(out, text.substr(a.innerStart, a.innerEnd - a.innerStart),
                              base + a.innerStart, depth + 1);
            }
            break;
        case Atom::Kind::None:
            break;
        }
        if (a.end > skipTo) {
            skipTo = a.end;
        }
    }
    for (const Pair& p : pairs) {
        pushSpan(out, base, p.delimLo, p.delimHi, p.kind);
    }
}

void InlineScanner::appendSpans(std::vector<Span>& out, std::string_view text, std::uint32_t base)
{
    appendSpansAt(out, text, base, 0);
}

} // namespace cimplenote
