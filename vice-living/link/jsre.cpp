#include "jsre.h"

#include <algorithm>
#include <cstring>

namespace re {
namespace {
enum { kChar, kAny, kSet, kSplit, kJump, kSave, kBol, kEol, kWord, kNotWord, kAhead, kNotAhead, kBehind, kNotBehind, kDone, kBack, kMark, kCheck };
constexpr char32_t kKind = 0x110000;  // a set's entry for a whole kind of letter: {kKind, letter}

bool digit(char32_t c) { return c >= '0' && c <= '9'; }
bool word(char32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || digit(c) || c == '_'; }
bool white(char32_t c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0xA0 || c == 0xFEFF || c == 0x2028 || c == 0x2029 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0x1680; }
bool letter(char32_t c) {
    if (c < 0xAA) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA;
    if (c == 0xD7 || c == 0xF7 || (c >= 0x2C2 && c <= 0x36F) || (c >= 0x482 && c <= 0x489) || (c >= 0x591 && c <= 0x5CF) || (c >= 0x600 && c <= 0x61F) || (c >= 0x64B && c <= 0x66D)) return false;
    return !((c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x3004) || (c >= 0x3007 && c <= 0x3030) || (c >= 0xE000 && c <= 0xF8FF) || (c >= 0xFE00 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF20) || (c >= 0x1F000 && c <= 0x1FAFF));
}
bool kindHas(char32_t k, char32_t c) {
    switch (k) {
        case 'd': return digit(c);
        case 'D': return !digit(c);
        case 'w': return word(c);
        case 'W': return !word(c);
        case 's': return white(c);
        case 'S': return !white(c);
        case 'L': return letter(c);
        case 'l': return !letter(c);
        case 'N': return digit(c) || (c >= 0x660 && c <= 0x669) || (c >= 0x6F0 && c <= 0x6F9) || (c >= 0xB2 && c <= 0xB3) || c == 0xB9 || (c >= 0xBC && c <= 0xBE);
        case 'n': return !kindHas('N', c);
        default: return false;
    }
}
char32_t fold(char32_t c) { return c < 0x10000 ? lower(char16_t(c)) : c; }
bool inSet(const Set& s, char32_t c, bool icase) {
    bool in = false;
    for (const auto& r : s.l) {
        if (r.first == kKind ? kindHas(r.second, c) : c >= r.first && c <= r.second) { in = true; break; }
        if (icase && r.first != kKind) {
            const char32_t a = fold(c), b = c < 0x10000 ? upper(char16_t(c)) : c;
            if ((a >= r.first && a <= r.second) || (b >= r.first && b <= r.second)) { in = true; break; }
        }
    }
    return in != s.no;
}

struct Maker {
    const std::u16string& s;
    Prog* p;
    size_t i = 0;
    std::string why;
    int at() const { return i < s.size() ? int(s[i]) : -1; }
    int put(int op, int x = 0, int y = 0) { p->c.push_back({op, x, y}); return int(p->c.size()) - 1; }
    bool bad(const char* w) { if (why.empty()) why = w; return false; }
    char32_t letterAt() {  // one letter; two halves are one with the u flag
        const char16_t c = s[i++];
        if (p->wide && c >= 0xD800 && c < 0xDC00 && i < s.size()) return 0x10000 + ((char32_t(c) - 0xD800) << 10) + (s[i++] - 0xDC00);
        return c;
    }
    int hex(int n) { int u = 0; for (; n && i < s.size(); --n, ++i) { const int c = s[i]; u = u * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); } return u; }
    // behind a backslash: a letter (true) or a kind (false, in *kind)
    bool escaped(char32_t* c, char32_t* kind) {
        const int e = at();
        ++i;
        *kind = 0;
        switch (e) {
            case 'd': case 'D': case 'w': case 'W': case 's': case 'S': *kind = char32_t(e); return false;
            case 'p': case 'P': {
                const size_t a = s.find(u'{', i), b = s.find(u'}', i);
                if (a != i || b == std::u16string::npos) { bad("\\p without {}"); return false; }
                const char16_t k = s[a + 1];
                if (k != 'L' && k != 'N') { bad("only \\p{L} and \\p{N} are known"); return false; }
                i = b + 1, *kind = e == 'p' ? k : char32_t(k | 32);
                return false;
            }
            case 'n': *c = '\n'; return true;
            case 'r': *c = '\r'; return true;
            case 't': *c = '\t'; return true;
            case 'f': *c = '\f'; return true;
            case 'v': *c = '\v'; return true;
            case '0': *c = 0; return true;
            case 'x': *c = char32_t(hex(2)); return true;
            case 'u':
                if (at() == '{') { ++i; char32_t u = 0; while (at() != '}' && at() >= 0) u = u * 16 + char32_t(hex(1)); ++i; *c = u; }
                else *c = char32_t(hex(4));
                return true;
            case -1: bad("a \\ at the end"); return false;
            default: *c = char32_t(e); return true;
        }
    }
    bool set() {  // behind [
        Set x;
        if (at() == '^') x.no = true, ++i;
        while (at() != ']') {
            if (at() < 0) return bad("a [ without its end");
            char32_t a = 0, k = 0;
            if (at() == '\\') { ++i; if (at() == 'b') ++i, a = 8; else if (!escaped(&a, &k)) { if (!k) return false; x.l.emplace_back(kKind, k); continue; } }
            else a = letterAt();
            if (at() == '-' && i + 1 < s.size() && s[i + 1] != ']') {
                ++i;
                char32_t b = 0;
                if (at() == '\\') { ++i; if (!escaped(&b, &k)) { if (!k) return false; x.l.emplace_back(a, a), x.l.emplace_back('-', '-'), x.l.emplace_back(kKind, k); continue; } }
                else b = letterAt();
                if (b < a) return bad("a range the wrong way round");
                x.l.emplace_back(a, b);
            } else x.l.emplace_back(a, a);
        }
        ++i;
        put(kSet, int(p->sets.size()));
        p->sets.push_back(x);
        return true;
    }
    bool atom() {
        const int c = at();
        if (c == '(') {
            ++i;
            int look = -1, group = -1;
            if (at() == '?') {
                ++i;
                if (at() == ':') ++i;
                else if (at() == '=') ++i, look = kAhead;
                else if (at() == '!') ++i, look = kNotAhead;
                else if (at() == '<' && i + 1 < s.size() && (s[i + 1] == '=' || s[i + 1] == '!')) look = s[i + 1] == '=' ? kBehind : kNotBehind, i += 2;
                else if (at() == '<') { while (at() >= 0 && at() != '>') ++i; ++i, group = p->groups++; }
                else return bad("a (? that isn't known");
            } else group = p->groups++;
            const int from = look >= 0 ? put(look) : group >= 0 ? put(kSave, group * 2) : -1;
            if (!either()) return false;
            if (at() != ')') return bad("a ( without its end");
            ++i;
            if (look >= 0) put(kDone), p->c[size_t(from)].x = int(p->c.size());
            else if (group >= 0) put(kSave, group * 2 + 1);
            return true;
        }
        if (c == '[') { ++i; return set(); }
        if (c == '.') { ++i, put(kAny); return true; }
        if (c == '\\') {
            ++i;
            if (at() >= '1' && at() <= '9') { put(kBack, at() - '0'), ++i; return true; }
            char32_t x = 0, k = 0;
            if (escaped(&x, &k)) { put(kChar, int(p->icase ? fold(x) : x)); return true; }
            if (!k) return false;
            Set st;
            st.l.emplace_back(kKind, k);
            put(kSet, int(p->sets.size())), p->sets.push_back(st);
            return true;
        }
        if (c == '*' || c == '+' || c == '?') return bad("nothing to repeat");
        const char32_t x = letterAt();
        put(kChar, int(p->icase ? fold(x) : x));
        return true;
    }
    bool piece() {
        if (at() == '^') { ++i, put(kBol); return true; }
        if (at() == '$') { ++i, put(kEol); return true; }
        if (at() == '\\' && i + 1 < s.size() && (s[i + 1] == 'b' || s[i + 1] == 'B')) { put(s[i + 1] == 'b' ? kWord : kNotWord), i += 2; return true; }
        const int from = int(p->c.size()), groups = p->groups;
        const size_t src = i;
        if (!atom()) return false;
        int lo = 1, hi = 1;
        const int q = at();
        if (q == '*') lo = 0, hi = -1, ++i;
        else if (q == '+') lo = 1, hi = -1, ++i;
        else if (q == '?') lo = 0, hi = 1, ++i;
        else if (q == '{' && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9') {
            ++i, lo = 0;
            while (digit(char32_t(at()))) lo = lo * 10 + (s[i++] - '0');
            hi = lo;
            if (at() == ',') { ++i, hi = -1; if (digit(char32_t(at()))) { hi = 0; while (digit(char32_t(at()))) hi = hi * 10 + (s[i++] - '0'); } }
            if (at() != '}') return bad("a { without its end");
            ++i;
            if (lo > 200 || hi > 200) return bad("too many times");
        } else return true;
        const bool lazy = at() == '?';
        if (lazy) ++i;
        const size_t behind = i;
        p->c.resize(size_t(from));  // written again, as often as it takes
        const auto once = [&] { i = src; p->groups = groups; const bool ok = atom(); i = behind; return ok; };
        const auto split = [&](int a, int b) { Ins x{kSplit, a, b}; if (lazy) std::swap(x.x, x.y); return x; };
        for (int k = 0; k < lo; ++k) if (!once()) return false;
        if (hi < 0) {
            const int loop = p->loops++;
            const int top = put(kSplit);
            put(kMark, loop);
            if (!once()) return false;
            put(kCheck, loop), put(kJump, top);
            p->c[size_t(top)] = split(top + 1, int(p->c.size()));
        } else {
            std::vector<int> tops;
            for (int k = lo; k < hi; ++k) { tops.push_back(put(kSplit)); if (!once()) return false; }
            for (int t : tops) p->c[size_t(t)] = split(t + 1, int(p->c.size()));
        }
        if (!lo && hi == 0) { i = src; p->groups = groups; if (!atom()) return false; i = behind; p->c.resize(size_t(from)); }
        return true;
    }
    bool row() {
        while (at() >= 0 && at() != '|' && at() != ')') if (!piece()) return false;
        return true;
    }
    bool either() {
        std::vector<int> ends;
        for (;;) {
            const int top = put(kSplit);  // (turned into a plain step when nothing else follows)
            if (!row()) return false;
            if (at() != '|') { p->c[size_t(top)] = {kJump, top + 1, 0}; break; }
            ++i, ends.push_back(put(kJump));
            p->c[size_t(top)] = {kSplit, top + 1, int(p->c.size())};
        }
        for (int e : ends) p->c[size_t(e)].x = int(p->c.size());
        return true;
    }
};

struct Run {
    const Prog& p;
    const std::u16string& s;
    std::vector<int> cap, loop;
    struct Back { int pc, pos, what, was; };  // pc < 0: a remembered place to put back (what: its number; loops behind the groups)
    std::vector<Back> back;
    size_t steps = 0;
    Run(const Prog& prog, const std::u16string& text) : p(prog), s(text), cap(size_t(prog.groups) * 2, -1), loop(size_t(prog.loops), -1) {}
    char32_t at(int& i) const {
        const char16_t c = s[size_t(i++)];
        if (p.wide && c >= 0xD800 && c < 0xDC00 && size_t(i) < s.size() && s[size_t(i)] >= 0xDC00 && s[size_t(i)] < 0xE000) return 0x10000 + ((char32_t(c) - 0xD800) << 10) + (s[size_t(i++)] - 0xDC00);
        return c;
    }
    bool edge(int i) const { const bool a = i > 0 && word(s[size_t(i) - 1]), b = size_t(i) < s.size() && word(s[size_t(i)]); return a != b; }
    bool go(int pc, int i, int* end, int mustEnd = -1) {
        const size_t floor = back.size();
        const int n = int(s.size());
        for (;;) {
            bool ok = true;
            const Ins& c = p.c[size_t(pc)];
            if (++steps > 4000000) return back.resize(floor), false;  // (a pattern gone wild)
            switch (c.op) {
                case kChar: if (i < n) { const char32_t x = at(i); ok = int(p.icase ? fold(x) : x) == c.x; } else ok = false; ++pc; break;
                case kAny: if (i < n) { const char32_t x = at(i); ok = p.dots || !(x == '\n' || x == '\r' || x == 0x2028 || x == 0x2029); } else ok = false; ++pc; break;
                case kSet: if (i < n) ok = inSet(p.sets[size_t(c.x)], at(i), p.icase); else ok = false; ++pc; break;
                case kSplit: back.push_back({c.y, i, 0, 0}), pc = c.x; break;
                case kJump: pc = c.x; break;
                case kSave: back.push_back({-1, 0, c.x, cap[size_t(c.x)]}), cap[size_t(c.x)] = i, ++pc; break;
                case kMark: back.push_back({-1, 0, int(cap.size()) + c.x, loop[size_t(c.x)]}), loop[size_t(c.x)] = i, ++pc; break;
                case kCheck: ok = loop[size_t(c.x)] != i, ++pc; break;  // went round without taking anything
                case kBol: ok = i == 0 || (p.lines && s[size_t(i) - 1] == '\n'), ++pc; break;
                case kEol: ok = i == n || (p.lines && s[size_t(i)] == '\n'), ++pc; break;
                case kWord: ok = edge(i), ++pc; break;
                case kNotWord: ok = !edge(i), ++pc; break;
                case kBack: {
                    const int a = cap[size_t(c.x) * 2 < cap.size() ? size_t(c.x) * 2 : 0], b = cap[size_t(c.x) * 2 + 1 < cap.size() ? size_t(c.x) * 2 + 1 : 1];
                    if (a >= 0 && b >= 0) { ok = s.compare(size_t(i), size_t(b - a), s, size_t(a), size_t(b - a)) == 0 && i + b - a <= n; if (ok) i += b - a; }
                    ++pc;
                    break;
                }
                case kAhead: case kNotAhead: case kBehind: case kNotBehind: {
                    int e = 0;
                    bool got = false;
                    const size_t was = back.size();
                    if (c.op == kAhead || c.op == kNotAhead) got = go(pc + 1, i, &e);
                    else for (int k = i; k >= 0 && !got; --k) got = go(pc + 1, k, &e, i);
                    (void)was;
                    ok = got == (c.op == kAhead || c.op == kBehind), pc = c.x;
                    break;
                }
                case kDone:
                    if (mustEnd < 0 || i == mustEnd) {
                        *end = i;
                        // what was remembered on the way may be put back later by the one who asked: only the other ways go
                        size_t keep = floor;
                        for (size_t k = floor; k < back.size(); ++k) if (back[k].pc < 0) back[keep++] = back[k];
                        back.resize(keep);
                        return true;
                    }
                    ok = false;
                    break;
                default: return false;
            }
            if (ok) continue;
            for (;;) {
                if (back.size() == floor) return false;
                const Back b = back.back();
                back.pop_back();
                if (b.pc >= 0) { pc = b.pc, i = b.pos; break; }
                if (size_t(b.what) < cap.size()) cap[size_t(b.what)] = b.was;
                else loop[size_t(b.what) - cap.size()] = b.was;
            }
        }
    }
};
}  // namespace

bool compile(const std::u16string& src, const std::u16string& flags, Prog* out, std::string* why) {
    *out = Prog();
    for (char16_t f : flags) {
        if (f == 'i') out->icase = true;
        else if (f == 'u') out->wide = true;
        else if (f == 'm') out->lines = true;
        else if (f == 's') out->dots = true;
        else if (f != 'g') { *why = "a flag that isn't known here"; return false; }
    }
    Maker m{src, out};
    if (!m.either() || !m.why.empty()) { *why = m.why.empty() ? "not understood" : m.why; return false; }
    if (m.at() >= 0) { *why = "a ) too many"; return false; }
    m.put(kDone);
    return true;
}
bool search(const Prog& p, const std::u16string& s, size_t from, std::vector<int>* m) {
    Run r(p, s);
    // a pattern that begins with ^ or a plain letter needs no try at most places
    size_t k = 0;
    while (k < p.c.size() && ((p.c[k].op == kJump && p.c[k].x == int(k) + 1))) ++k;
    const Ins first = k < p.c.size() ? p.c[k] : Ins{kDone};
    for (size_t i = from; i <= s.size(); ++i) {
        if (first.op == kBol && i && !p.lines) return false;
        if (first.op == kChar && !p.icase && !p.wide && (i >= s.size() || int(s[i]) != first.x)) continue;
        int end = 0;
        std::fill(r.cap.begin(), r.cap.end(), -1);
        r.back.clear();
        if (r.go(0, int(i), &end)) { *m = r.cap; (*m)[0] = int(i), (*m)[1] = end; return true; }
    }
    return false;
}

// ---- letters ---------------------------------------------------------------------------------------------------------
char16_t lower(char16_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? char16_t(c + 32) : c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return char16_t(c + 32);
    if (c == 0x178) return 0xFF;
    if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F) {
        const bool odd = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);  // there the big ones are the odd ones
        return (c & 1) == (odd ? 1 : 0) ? char16_t(c + 1) : c;
    }
    if (c >= 0x391 && c <= 0x3A9) return char16_t(c + 32);
    if (c == 0x386) return 0x3AC;
    if (c >= 0x388 && c <= 0x38A) return char16_t(c + 37);
    if (c == 0x38C) return 0x3CC;
    if (c == 0x38E || c == 0x38F) return char16_t(c + 63);
    if (c >= 0x410 && c <= 0x42F) return char16_t(c + 32);
    if (c >= 0x400 && c <= 0x40F) return char16_t(c + 80);
    if (c >= 0x490 && c <= 0x4FF && !(c & 1) && !(c >= 0x4C0 && c <= 0x4CF)) return char16_t(c + 1);
    return c;
}
char16_t upper(char16_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? char16_t(c - 32) : c;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return char16_t(c - 32);
    if (c == 0xFF) return 0x178;
    if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F && c != 0x178) {
        const bool odd = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
        return (c & 1) == (odd ? 0 : 1) ? char16_t(c - 1) : c;
    }
    if (c == 0x131) return 'I';
    if (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) return char16_t(c - 32);
    if (c == 0x3C2) return 0x3A3;
    if (c == 0x3AC) return 0x386;
    if (c >= 0x3AD && c <= 0x3AF) return char16_t(c - 37);
    if (c == 0x3CC) return 0x38C;
    if (c == 0x3CD || c == 0x3CE) return char16_t(c - 63);
    if (c >= 0x430 && c <= 0x44F) return char16_t(c - 32);
    if (c >= 0x450 && c <= 0x45F) return char16_t(c - 80);
    if (c >= 0x490 && c <= 0x4FF && (c & 1) && !(c >= 0x4C0 && c <= 0x4CF)) return char16_t(c - 1);
    return c;
}
char16_t base(char16_t c, char16_t* mark) {
    *mark = 0;
    if (c < 0xC0 || c > 0x17E) return c;
    // letter, then its accent: ` ' ^ ~ : o , v - . u " ;  (";" the little tail)
    static const char* const kLow = "A`A'A^A~A:Ao\0\0C,E`E'E^E:I`I'I^I:\0\0N~O`O'O^O~O:\0\0\0\0U`U'U^U:Y'\0\0\0\0a`a'a^a~a:ao\0\0c,e`e'e^e:i`i'i^i:\0\0n~o`o'o^o~o:\0\0\0\0u`u'u^u:y'\0\0y:";
    static const char* const kHigh = "A-a-AuauA;a;C'c'C^c^C.c.CvcvDvdv\0\0\0\0E-e-EueuE.e.E;e;EvevG^g^GuguG.g.G,g,H^h^\0\0\0\0I~i~I-i-IuiuI;i;I.\0\0\0\0\0\0J^j^K,k,\0\0L'l'L,l,Lvlv\0\0\0\0\0\0\0\0N'n'N,n,Nvnv\0\0\0\0\0\0O-o-OuouO\"o\"\0\0\0\0R'r'R,r,RvrvS's'S^s^S,s,SvsvT,t,Tvtv\0\0\0\0U~u~U-u-UuuuUouoU\"u\"U;u;W^w^Y^y^Y:Z'z'Z.z.Zvzv";
    const char* const t = c < 0x100 ? kLow + (c - 0xC0) * 2 : kHigh + (c - 0x100) * 2;
    if (!t[0]) return c;
    static const std::pair<char, char16_t> kMarks[] = {{'`', 0x300}, {'\'', 0x301}, {'^', 0x302}, {'~', 0x303}, {':', 0x308}, {'o', 0x30A}, {',', 0x327}, {'v', 0x30C}, {'-', 0x304}, {'.', 0x307}, {'u', 0x306}, {'"', 0x30B}, {';', 0x328}};
    for (const auto& m : kMarks) if (m.first == t[1]) *mark = m.second;
    return char16_t(t[0]);
}
int collate(const std::u16string& a, const std::u16string& b) {
    static const char kOrder[] = "\t\n\v\f\r _-,;:!?.'\"()[]{}@*/\\&#%`^+<=>|~$0123456789";
    const auto key = [](char16_t c) -> int {
        char16_t m;
        const char16_t l = lower(base(c, &m));
        if (l < 128) { if (l >= 'a' && l <= 'z') return 1000 + (l - 'a') * 4; const char* k = l ? strchr(kOrder, l) : nullptr; return k ? 1 + int(k - kOrder) : 90; }
        return letter(l) ? 2000 + l : 100 + l / 64;
    };
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) { const int x = key(a[i]), y = key(b[i]); if (x != y) return x < y ? -1 : 1; }
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (size_t i = 0; i < n; ++i) { char16_t x, y; base(a[i], &x), base(b[i], &y); if (x != y) return x < y ? -1 : 1; }
    for (size_t i = 0; i < n; ++i) { const bool x = lower(a[i]) != a[i], y = lower(b[i]) != b[i]; if (x != y) return x ? 1 : -1; }  // small ones first
    return 0;
}
}  // namespace re
