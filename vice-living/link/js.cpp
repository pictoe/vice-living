// A small JavaScript engine for Vice Living's own phone pages: see js.h. Read, then walked as a tree.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "js.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <deque>
#include <memory>

#include "jsre.h"

namespace js {
Vm* vm = nullptr;

// ---- text ------------------------------------------------------------------------------------------------------------
ustr wide(std::string_view s) {
    ustr o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        uint32_t u = n == 0 ? c : n == 1 ? c & 0x1F : n == 2 ? c & 0x0F : n == 3 ? c & 0x07 : 0;
        bool good = n >= 0 && i + size_t(n) < s.size();
        for (int k = 1; good && k <= n; ++k) {
            const unsigned char d = static_cast<unsigned char>(s[i + size_t(k)]);
            if ((d & 0xC0) != 0x80) good = false;
            u = u << 6 | (d & 0x3F);
        }
        if (!good) { o += char16_t(0xFFFD), ++i; continue; }
        i += size_t(n) + 1;
        if (u < 0x10000) o += char16_t(u);
        else u -= 0x10000, o += char16_t(0xD800 + (u >> 10)), o += char16_t(0xDC00 + (u & 0x3FF));
    }
    return o;
}
std::string utf8(std::u16string_view s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t u = s[i];
        if (u >= 0xD800 && u < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (s[++i] - 0xDC00);
        else if (u >= 0xD800 && u < 0xE000) u = 0xFFFD;
        if (u < 0x80) o += char(u);
        else if (u < 0x800) o += char(0xC0 | u >> 6), o += char(0x80 | (u & 63));
        else if (u < 0x10000) o += char(0xE0 | u >> 12), o += char(0x80 | (u >> 6 & 63)), o += char(0x80 | (u & 63));
        else o += char(0xF0 | u >> 18), o += char(0x80 | (u >> 12 & 63)), o += char(0x80 | (u >> 6 & 63)), o += char(0x80 | (u & 63));
    }
    return o;
}
double clockMs() {
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    return std::floor(double((uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime) / 10000) - 11644473600000.0);
}
static bool space(char16_t c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0xA0 || c == 0xFEFF || c == 0x2028 || c == 0x2029; }

// ---- the Vm ----------------------------------------------------------------------------------------------------------
struct Node;
struct Scope {  // the names of a function or a block: known once it has been read to its end
    Scope* up = nullptr;
    bool global = false, fn = false;
    std::vector<Str*> names;
    std::unordered_map<Str*, int> ix;
    int find(Str* s) const { const auto it = ix.find(s); return it == ix.end() ? -1 : it->second; }
    int add(Str* s) {
        const int k = find(s);
        if (k >= 0) return k;
        names.push_back(s);
        return ix[s] = int(names.size()) - 1;
    }
    bool real() const { return global || !names.empty(); }  // one without names gets no Env
};
struct Env : Cell {
    Env* up = nullptr;
    std::vector<Value> v;
    void trace() override;
    size_t bytes() const override { return sizeof(Env) + v.capacity() * sizeof(Value); }
};
struct Prom;
struct Fiber {
    void* h = nullptr;
    Fiber* by = nullptr;       // who goes on when this one stops
    std::function<Value()> work;
    Prom* out = nullptr;
    Value val;
    bool threw = false, waits = false;
    char *base = nullptr, *low = nullptr;  // the part of its stack in use while it waits
};
struct React { Value ok, bad; Prom* out = nullptr; Fiber* f = nullptr; };
struct Prom : Obj {
    int state = 0;  // 1 done, 2 failed
    bool heard = false;
    Value v;
    std::vector<React> then;
    Prom() { k = K::Promise; }
    void trace() override;
};
struct SvHash { size_t operator()(std::u16string_view s) const { return std::hash<std::u16string_view>()(s); } };
struct Key {  // what a Map or a Set tells things apart by
    Value v;
    bool operator==(const Key& o) const;
};
struct KeyHash { size_t operator()(const Key& k) const; };
struct MapObj : Obj {  // Map and Set, in the order things came in
    std::vector<std::pair<Value, Value>> e;
    std::vector<bool> gone;
    std::unordered_map<Key, size_t, KeyHash> at;
    size_t count = 0;
    void trace() override;
    size_t bytes() const override { return sizeof(MapObj) + e.capacity() * 64; }
};
struct Regex : Obj {
    re::Prog prog;
    ustr src, flags;
    Regex() { k = K::Regex; }
};
struct Timer { int id; double due, every; Value fn; std::vector<Value> args; };
struct Micro { React r; int state; Value v; };

struct Vm::In {
    Cell* heap = nullptr;
    size_t made = 0;  // since the last tidying
    std::unordered_map<std::u16string_view, Str*, SvHash> atoms;
    Scope global;
    Env* env = nullptr;
    std::vector<std::unique_ptr<Node>> nodes;
    std::vector<std::unique_ptr<Scope>> scopes;
    std::vector<Cell*> marks;
    std::deque<Micro> micro;
    std::vector<Timer> timers;
    int nextTimer = 1;
    void* home = nullptr;  // the thread, as a fiber
    bool converted = false;
    Fiber* cur = nullptr;
    std::vector<std::unique_ptr<Fiber>> fibers;
    std::vector<Fiber*> free;
    int depth = 0;
    std::unordered_map<Str*, Value> strM, arrM, numM, fnM, mapM, setM, reM, promM;
    Str *length, *size, *message, *name, *lastIndex, *index, *proto, *toStringS;
};
static Vm::In& in() { return *vm->in; }

template <class X> X* mk() {
    X* x = new X;
    x->next = in().heap, in().heap = x, ++vm->cells, ++in().made;
    return x;
}
void reach(Cell* c) {
    if (c && !c->mark) c->mark = true, in().marks.push_back(c);
}
void reach(const Value& v) { if (v.t == T::Str || v.t == T::Obj) reach(v.c); }
void adopt(Cell* x) { x->next = in().heap, in().heap = x, ++vm->cells, ++in().made; }
void Str::trace() { reach(l), reach(r); }
void Obj::trace() { for (auto& x : p) reach(x.first), reach(x.second); }
void Arr::trace() { Obj::trace(); for (auto& x : a) reach(x); }
void Func::trace() { Obj::trace(), reach(env), reach(self); }
void Env::trace() { reach(up); for (auto& x : v) reach(x); }
void Prom::trace() { Obj::trace(), reach(v); for (auto& t : then) { reach(t.ok), reach(t.bad), reach(t.out); } }
void MapObj::trace() { Obj::trace(); for (size_t i = 0; i < e.size(); ++i) if (!gone[i]) reach(e[i].first), reach(e[i].second); }

void Str::flat() const {
    ustr out(len, u'\0');
    size_t end = len;
    std::vector<const Str*> todo{this};
    while (!todo.empty()) {  // from the back: a text put together piece by piece leans to the left
        const Str* s = todo.back();
        todo.pop_back();
        if (s->l) { todo.push_back(s->l), todo.push_back(s->r); continue; }
        end -= s->v.size();
        memcpy(&out[end], s->v.data(), s->v.size() * 2);
    }
    v.swap(out);
    l = r = nullptr;
}
Str* str(ustr s) {
    Str* x = mk<Str>();
    in().made += s.size() / 64;  // (long texts count for more: the list of all homes, read every few seconds, filled the memory)
    x->len = uint32_t(s.size()), x->v = std::move(s);
    return x;
}
Str* str(const char* s) { return str(wide(s)); }
Str* atom(std::u16string_view s) {
    const auto it = in().atoms.find(s);
    if (it != in().atoms.end()) return it->second;
    Str* x = str(ustr(s));
    x->atom = true;
    in().atoms.emplace(std::u16string_view(x->v), x);
    return x;
}
Str* atom(const char* s) { return atom(std::u16string_view(wide(s))); }
static Str* known(const Str* s) {  // the name there is for this text; nullptr: nothing is called that
    if (s->atom) return const_cast<Str*>(s);
    const auto it = in().atoms.find(std::u16string_view(s->text()));
    return it == in().atoms.end() ? nullptr : it->second;
}
Obj* object() { return mk<Obj>(); }
Arr* array() { return mk<Arr>(); }
Func* native(Native f) { Func* x = mk<Func>(); x->nat = std::move(f); return x; }

int Obj::at(Str* key) const {
    if (ix) { const auto it = ix->find(key); return it == ix->end() ? -1 : int(it->second); }
    for (size_t i = 0; i < p.size(); ++i) if (p[i].first == key) return int(i);
    return -1;
}
void Obj::put(Str* key, Value v) {
    const int i = at(key);
    if (i >= 0) { p[size_t(i)].second = v; return; }
    p.emplace_back(key, v);
    if (ix) (*ix)[key] = uint32_t(p.size() - 1);
    else if (p.size() > 12) { ix = new std::unordered_map<Str*, uint32_t>; for (size_t k = 0; k < p.size(); ++k) (*ix)[p[k].first] = uint32_t(k); }
}
void Obj::drop(Str* key) {
    const int i = at(key);
    if (i < 0) return;
    p.erase(p.begin() + i);
    if (ix) { ix->clear(); for (size_t k = 0; k < p.size(); ++k) (*ix)[p[k].first] = uint32_t(k); }
}

void fail(const std::string& what) {
    Obj* e = object();
    e->k = K::Error;
    const size_t c = what.find(": ");
    const bool named = c != std::string::npos && c < 16 && what.find("Error") < c;
    e->put(in().name, str(named ? what.substr(0, c).c_str() : "TypeError"));
    e->put(in().message, str(wide(named ? what.substr(c + 2) : what)));
    throw Throw{Value(e)};
}

// ---- turning one kind of value into another --------------------------------------------------------------------------
static ustr fromDigits(double d) {
    if (d != d) return u"NaN";
    if (d == 0) return u"0";
    if (std::isinf(d)) return d < 0 ? u"-Infinity" : u"Infinity";
    if (std::fabs(d) < 1e15 && d == std::floor(d)) {
        char b[32];
        const auto r = std::to_chars(b, b + sizeof b, int64_t(d));
        return ustr(b, r.ptr);
    }
    char b[64];
    const auto r = std::to_chars(b, b + sizeof b, std::fabs(d), std::chars_format::scientific);  // the shortest that reads back the same
    const std::string s(b, r.ptr);
    const size_t e = s.find('e');
    std::string dig;
    for (char c : s.substr(0, e)) if (c != '.') dig += c;
    const int n = atoi(s.c_str() + e + 1) + 1, k = int(dig.size());
    std::string o = d < 0 ? "-" : "";
    if (k <= n && n <= 21) o += dig + std::string(size_t(n - k), '0');
    else if (0 < n && n <= 21) o += dig.substr(0, size_t(n)) + "." + dig.substr(size_t(n));
    else if (-6 < n && n <= 0) o += "0." + std::string(size_t(-n), '0') + dig;
    else o += dig.substr(0, 1) + (k > 1 ? "." + dig.substr(1) : "") + "e" + (n - 1 < 0 ? "-" : "+") + std::to_string(std::abs(n - 1));
    return ustr(o.begin(), o.end());
}
static ustr joined(const Arr* a, const ustr& by) {
    if (in().depth > 200) return ustr();
    ustr o;
    ++in().depth;
    for (size_t i = 0; i < a->a.size(); ++i) {
        if (i) o += by;
        if (!a->a[i].nil()) { if (a->a[i].isStr()) o += a->a[i].s->text(); else o += toStr(a->a[i]); }
    }
    --in().depth;
    return o;
}
ustr toStr(const Value& v) {
    switch (v.t) {
        case T::Undef: return u"undefined";
        case T::Null: return u"null";
        case T::Bool: return v.b ? u"true" : u"false";
        case T::Num: return fromDigits(v.n);
        case T::Str: return v.s->text();
        default: break;
    }
    if (v.o->k == K::Array) return joined(static_cast<Arr*>(v.o), u",");
    if (v.o->k == K::Error) {
        const ustr n = toStr(v.o->own(in().name)), m = toStr(v.o->own(in().message));
        return m.empty() ? n : n + u": " + m;
    }
    if (v.o->k == K::Regex) return u"/" + static_cast<Regex*>(v.o)->src + u"/" + static_cast<Regex*>(v.o)->flags;
    if (v.o->k == K::Func) return u"function () { }";
    const Value own = v.o->own(in().toStringS);
    if (own.isObj() && own.o->k == K::Func) return toStr(call(own, v, {}));
    return u"[object Object]";
}
Str* toS(const Value& v) { return v.isStr() ? v.s : str(toStr(v)); }
static double strNum(const ustr& s) {
    size_t a = 0, b = s.size();
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    if (a == b) return 0;
    std::string t;
    for (size_t i = a; i < b; ++i) { if (s[i] > 126) return NAN; t += char(s[i]); }
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) {
        char* end = nullptr;
        const unsigned long long x = strtoull(t.c_str() + 2, &end, 16);
        return *end ? NAN : double(x);
    }
    if (t == "Infinity" || t == "+Infinity") return INFINITY;
    if (t == "-Infinity") return -INFINITY;
    for (char c : t) if (!strchr("0123456789.eE+-", c)) return NAN;
    double d = 0;
    const char* from = t.c_str() + (t[0] == '+');
    const auto r = std::from_chars(from, t.c_str() + t.size(), d);
    return r.ec == std::errc() && r.ptr == t.c_str() + t.size() ? d : NAN;
}
double toNum(const Value& v) {
    switch (v.t) {
        case T::Undef: return NAN;
        case T::Null: return 0;
        case T::Bool: return v.b ? 1 : 0;
        case T::Num: return v.n;
        case T::Str: return strNum(v.s->text());
        default: return strNum(toStr(v));
    }
}
bool truthy(const Value& v) {
    switch (v.t) {
        case T::Undef: case T::Null: return false;
        case T::Bool: return v.b;
        case T::Num: return v.n == v.n && v.n != 0;
        case T::Str: return v.s->len != 0;
        default: return true;
    }
}
static int32_t toInt(const Value& v) {
    const double d = toNum(v);
    if (d != d || std::isinf(d)) return 0;
    return int32_t(uint32_t(int64_t(std::fmod(std::trunc(d), 4294967296.0))));
}
static bool same(const Value& a, const Value& b) {  // ===
    if (a.t != b.t) return false;
    switch (a.t) {
        case T::Undef: case T::Null: return true;
        case T::Bool: return a.b == b.b;
        case T::Num: return a.n == b.n;
        case T::Str: return a.s == b.s || (a.s->len == b.s->len && !(a.s->atom && b.s->atom) && a.s->text() == b.s->text());
        default: return a.o == b.o;
    }
}
static bool loose(const Value& a, const Value& b) {  // ==
    if (a.t == b.t) return same(a, b);
    if (a.nil() || b.nil()) return a.nil() && b.nil();
    if (a.isObj() && b.isObj()) return a.o == b.o;
    if (a.isObj()) return loose(Value(toS(a)), b);
    if (b.isObj()) return loose(a, Value(toS(b)));
    return toNum(a) == toNum(b);
}
bool Key::operator==(const Key& o) const { return same(v, o.v) || (v.t == T::Num && o.v.t == T::Num && v.n != v.n && o.v.n != o.v.n); }
size_t KeyHash::operator()(const Key& k) const {
    switch (k.v.t) {
        case T::Str: return std::hash<std::u16string_view>()(k.v.s->text());
        case T::Num: return std::hash<double>()(k.v.n == 0 ? 0 : k.v.n);
        case T::Obj: return std::hash<void*>()(k.v.o);
        default: return size_t(k.v.t) * 7 + (k.v.t == T::Bool && k.v.b);
    }
}
std::string say(const Value& v) { return utf8(toStr(v)); }

// ---- a thing's parts -------------------------------------------------------------------------------------------------
static bool indexOf(const Str* s, size_t* out) {
    const ustr& t = s->text();
    if (t.empty() || t.size() > 9 || (t[0] == '0' && t.size() > 1)) return false;
    size_t n = 0;
    for (char16_t c : t) { if (c < '0' || c > '9') return false; n = n * 10 + (c - '0'); }
    *out = n;
    return true;
}
static Value method(const std::unordered_map<Str*, Value>& m, Str* key) {
    const auto it = m.find(key);
    return it == m.end() ? Value() : it->second;
}
Value get(const Value& base, Str* key) {  // key: an atom
    switch (base.t) {
        case T::Undef: case T::Null: fail("Cannot read properties of " + std::string(base.t == T::Null ? "null" : "undefined") + " (reading '" + utf8(key->text()) + "')");
        case T::Bool: return Value();
        case T::Num: return method(in().numM, key);
        case T::Str: {
            if (key == in().length) return double(base.s->len);
            size_t i;
            if (indexOf(key, &i)) return i < base.s->len ? Value(atom(std::u16string_view(base.s->text()).substr(i, 1))) : Value();
            return method(in().strM, key);
        }
        default: break;
    }
    Obj* o = base.o;
    const int i = o->at(key);
    if (i >= 0) return o->p[size_t(i)].second;
    switch (o->k) {
        case K::Array: {
            Arr* a = static_cast<Arr*>(o);
            if (key == in().length) return double(a->a.size());
            size_t k;
            if (indexOf(key, &k)) return k < a->a.size() ? a->a[k] : Value();
            return method(in().arrM, key);
        }
        case K::Func: return key == in().length ? Value(0) : method(in().fnM, key);
        case K::Map: case K::Set: return key == in().size ? Value(double(static_cast<MapObj*>(o)->count)) : method(o->k == K::Map ? in().mapM : in().setM, key);
        case K::Promise: return method(in().promM, key);
        case K::Regex: return method(in().reM, key);
        case K::Host: { Value v; return o->hostGet(key, &v) ? v : Value(); }
        default: return Value();
    }
}
static void setLength(Arr* a, double n) { if (n >= 0 && n < 5e6) a->a.resize(size_t(n)); }
void set(const Value& base, Str* key, const Value& v) {
    if (base.nil()) fail("Cannot set properties of " + std::string(base.t == T::Null ? "null" : "undefined") + " (setting '" + utf8(key->text()) + "')");
    if (!base.isObj()) return;
    if (base.o->k == K::Array) {
        Arr* a = static_cast<Arr*>(base.o);
        size_t k;
        if (indexOf(key, &k)) { if (k >= a->a.size()) setLength(a, double(k) + 1); if (k < a->a.size()) a->a[k] = v; return; }
        if (key == in().length) { setLength(a, toNum(v)); return; }
    }
    if (base.o->k == K::Host && base.o->hostSet(key, v)) return;
    base.o->put(key, v);
}
static Value getBy(const Value& base, const Value& key) {
    if (key.t == T::Num && key.n >= 0 && key.n == std::floor(key.n)) {
        if (base.t == T::Obj && base.o->k == K::Array) { Arr* a = static_cast<Arr*>(base.o); return key.n < double(a->a.size()) ? a->a[size_t(key.n)] : Value(); }
        if (base.t == T::Str) return key.n < double(base.s->len) ? Value(atom(std::u16string_view(base.s->text()).substr(size_t(key.n), 1))) : Value();
    }
    if (base.nil()) fail("Cannot read properties of " + std::string(base.t == T::Null ? "null" : "undefined") + " (reading '" + utf8(toStr(key)) + "')");
    Str* const s = key.isStr() ? key.s : str(toStr(key));
    Str* const a = known(s);
    if (!a && !(base.t == T::Str || (base.t == T::Obj && (base.o->k == K::Array || base.o->k == K::Host)))) return Value();  // nothing is called that
    return get(base, a ? a : atom(std::u16string_view(s->text())));
}
static void setBy(const Value& base, const Value& key, const Value& v) {
    if (key.t == T::Num && base.t == T::Obj && base.o->k == K::Array && key.n >= 0 && key.n == std::floor(key.n)) {
        Arr* a = static_cast<Arr*>(base.o);
        if (key.n >= double(a->a.size())) setLength(a, key.n + 1);
        if (key.n < double(a->a.size())) a->a[size_t(key.n)] = v;
        return;
    }
    const Str* s = key.isStr() ? key.s : str(toStr(key));
    set(base, s->atom ? const_cast<Str*>(s) : atom(std::u16string_view(s->text())), v);
}
static std::vector<Str*> keysOf(const Obj* o) {  // whole numbers first, by size; then as they came
    std::vector<Str*> k;
    std::vector<std::pair<size_t, Str*>> num;
    for (const auto& x : o->p) { size_t i; if (indexOf(x.first, &i)) num.emplace_back(i, x.first); else k.push_back(x.first); }
    if (num.empty()) return k;
    std::sort(num.begin(), num.end());
    std::vector<Str*> all;
    for (const auto& x : num) all.push_back(x.second);
    all.insert(all.end(), k.begin(), k.end());
    return all;
}
static std::vector<Value> listOf(const Value& v) {  // what "for (const x of v)" and "...v" go through
    if (v.isStr()) {
        std::vector<Value> o;
        const ustr t = v.s->text();
        for (size_t i = 0; i < t.size(); ++i) {
            const bool two = t[i] >= 0xD800 && t[i] < 0xDC00 && i + 1 < t.size();
            o.push_back(atom(std::u16string_view(t).substr(i, two ? 2 : 1)));
            i += two;
        }
        return o;
    }
    if (v.isObj() && v.o->k == K::Array) return static_cast<Arr*>(v.o)->a;
    if (v.isObj() && (v.o->k == K::Map || v.o->k == K::Set)) {
        std::vector<Value> o;
        MapObj* m = static_cast<MapObj*>(v.o);
        for (size_t i = 0; i < m->e.size(); ++i) {
            if (m->gone[i]) continue;
            if (v.o->k == K::Set) { o.push_back(m->e[i].first); continue; }
            Arr* a = array();
            a->a = {m->e[i].first, m->e[i].second};
            o.push_back(a);
        }
        return o;
    }
    fail((v.undef() ? "undefined" : v.t == T::Null ? "null" : say(v)) + " is not iterable");
}

// ---- promises, and functions that wait -------------------------------------------------------------------------------
static void settle(Prom* p, int state, Value v) {
    if (p->state) return;
    p->state = state, p->v = v;
    for (React& r : p->then) in().micro.push_back({r, state, v});
    p->then.clear();
}
static void listen(Prom* p, React r) {
    p->heard = true;
    if (p->state) in().micro.push_back({r, p->state, p->v});
    else p->then.push_back(r);
}
static void resolve(Prom* p, Value v) {
    if (v.isObj() && v.o->k == K::Promise && v.o != p) { React r; r.out = p; listen(static_cast<Prom*>(v.o), r); return; }
    settle(p, 1, v);
}
static Prom* promised(const Value& v) {
    if (v.isObj() && v.o->k == K::Promise) return static_cast<Prom*>(v.o);
    Prom* p = mk<Prom>();
    settle(p, 1, v);
    return p;
}
Value resolved(Value v) { return Value(promised(v)); }
Value rejected(const std::string& why) {
    Prom* p = mk<Prom>();
    try { fail("Error: " + why); } catch (const Throw& t) { settle(p, 2, t.v); }
    return Value(p);
}
static void resume(Fiber* f) {
    f->by = in().cur, f->waits = false;
    in().cur = f;
    const int depth = in().depth;
    in().depth = 0;
    SwitchToFiber(f->h);
    in().depth = depth;
    in().cur = f->by;
}
static void WINAPI fiberMain(void* me) {
    Fiber* const f = static_cast<Fiber*>(me);
    char here;
    f->base = &here;
    for (;;) {
        Value v;
        bool bad = false;
        try { v = f->work(); } catch (const Throw& t) { v = t.v, bad = true; } catch (const std::exception&) { bad = true; }
        f->work = nullptr;
        if (bad) settle(f->out, 2, v);
        else resolve(f->out, v);
        f->out = nullptr;
        in().free.push_back(f);
        SwitchToFiber(f->by ? f->by->h : in().home);
    }
}
static Value startAsync(std::function<Value()> work) {
    Fiber* f;
    if (!in().free.empty()) f = in().free.back(), in().free.pop_back();
    else {
        if (in().fibers.size() >= 200) fail("RangeError: too many things waiting at once");
        in().fibers.push_back(std::make_unique<Fiber>());
        f = in().fibers.back().get();
        f->h = CreateFiberEx(64 << 10, 1 << 20, 0, &fiberMain, f);
        if (!f->h) { in().fibers.pop_back(); fail("no fiber"); }
    }
    Prom* const p = mk<Prom>();
    f->work = std::move(work), f->out = p;
    resume(f);
    return Value(p);
}
static Value await(const Value& v) {
    Fiber* const f = in().cur;
    if (!f) fail("SyntaxError: await outside of an async function");
    React r;
    r.f = f;
    listen(promised(v), r);
    f->waits = true;
    CONTEXT regs;  // what the registers hold comes onto the stack: the collector looks there
    RtlCaptureContext(&regs);
    f->low = reinterpret_cast<char*>(&regs);
    SwitchToFiber(f->by ? f->by->h : in().home);
    const Value got = f->val;
    f->val = Value();
    if (f->threw) { f->threw = false; throw Throw{got}; }
    return got;
}

// ---- the tree --------------------------------------------------------------------------------------------------------
enum Flow { kOn, kBreak, kContinue, kReturn };
struct Frame { Env* env; Value self, ret; };
struct Node {
    int line = 0;
    virtual ~Node() {}
    virtual Value ev(Frame&) { return Value(); }
    virtual Flow ex(Frame& f) { ev(f); return kOn; }
    virtual void assign(Frame&, const Value&) { fail("SyntaxError: can't be given a value"); }  // = and what a name is made with
    virtual void declare(Scope*) {}
    virtual Value evCallee(Frame& f, Value*) { return ev(f); }  // and what "this" is in the call
};
using N = Node*;
struct FnDecl;
struct FnNode : Node {
    Scope* scope = nullptr;
    std::vector<N> params;  // names, patterns, Default, Rest
    std::vector<N> body;
    std::vector<FnDecl*> hoisted;
    N expr = nullptr;
    bool arrow = false, async = false, plain = true;  // plain: every parameter is a name
    Value ev(Frame& f) override {
        Func* x = mk<Func>();
        x->node = this, x->env = f.env;
        if (arrow) x->self = f.self;
        return Value(x);
    }
};
struct FnDecl : Node {
    FnNode* fn = nullptr;
    N name = nullptr;
};
static Env* enter(Scope* s, Env* up) {
    if (!s->real()) return up;
    Env* e = mk<Env>();
    e->up = up;
    e->v.resize(s->names.size());
    return e;
}
static void hoist(const std::vector<FnDecl*>& l, Frame& f) { for (FnDecl* d : l) d->name->assign(f, d->fn->ev(f)); }
static Flow runAll(const std::vector<N>& l, Frame& f) {
    for (N s : l) if (const Flow w = s->ex(f)) return w;
    return kOn;
}
static std::string g_where;  // the line an error came from, for the log
static Value runBody(FnNode* n, Env* up, Value self, const Value* a, int count) {
    if (in().depth > 900) fail("RangeError: Maximum call stack size exceeded");
    struct Deep { Deep() { ++in().depth; } ~Deep() { --in().depth; } } deep;
    Frame f{enter(n->scope, up), self, Value()};
    for (size_t i = 0; i < n->params.size(); ++i) {
        struct RestTag;
        n->params[i]->assign(f, int(i) < count ? a[i] : Value());
    }
    hoist(n->hoisted, f);
    if (n->expr) return n->expr->ev(f);
    return runAll(n->body, f) == kReturn ? f.ret : Value();
}
struct Rest : Node {  // ...x at the end of the parameters, or of a pattern
    N to = nullptr;
};
static Value callFn(const Value& fv, const Value& self, Value* a, int n) {
    if (!fv.isObj() || fv.o->k != K::Func) fail(say(fv) + " is not a function");
    Func* const fn = static_cast<Func*>(fv.o);
    if (fn->nat) return fn->nat(self, a, n);
    FnNode* const nd = fn->node;
    const Value me = nd->arrow ? fn->self : self;
    std::vector<Value> more;
    if (!nd->params.empty()) if (Rest* r = dynamic_cast<Rest*>(nd->params.back())) {
        (void)r;
        const size_t k = nd->params.size() - 1;
        Arr* rest = array();
        for (size_t i = k; i < size_t(n); ++i) rest->a.push_back(a[i]);
        more.assign(a, a + std::min(size_t(n), k));
        more.resize(k);
        more.push_back(rest);
        a = more.data(), n = int(more.size());
    }
    if (!nd->async) return runBody(nd, fn->env, me, a, n);
    auto args = std::make_shared<std::vector<Value>>(a, a + n);
    Env* const env = fn->env;
    return startAsync([nd, env, me, args] { return runBody(nd, env, me, args->data(), int(args->size())); });
}
Value call(const Value& fn, Value self, std::vector<Value> args) { return callFn(fn, self, args.data(), int(args.size())); }

struct Lit : Node {
    Value v;
    Value ev(Frame&) override { return v; }
};
struct This : Node { Value ev(Frame& f) override { return f.self; } };
struct Name : Node {
    Str* s;
    Scope* sc;
    int hops = -1, slot = 0;
    bool find() {
        if (hops >= 0) return true;
        int h = 0;
        for (Scope* x = sc; x; x = x->up) {
            const int k = x->find(s);
            if (k >= 0) { slot = k, hops = h; return true; }
            h += x->real();
        }
        return false;
    }
    Value& at(Frame& f) {
        Env* e = f.env;
        for (int h = hops; h; --h) e = e->up;
        if (size_t(slot) >= e->v.size()) e->v.resize(size_t(slot) + 1);  // (the global one grows with every script)
        return e->v[size_t(slot)];
    }
    Value ev(Frame& f) override {
        if (!find()) fail("ReferenceError: " + utf8(s->text()) + " is not defined");
        return at(f);
    }
    void assign(Frame& f, const Value& v) override {
        if (!find()) in().global.add(s), find();
        at(f) = v;
    }
    void declare(Scope* to) override { to->add(s); }
};
struct Member : Node {
    N of = nullptr, by = nullptr;
    Str* key = nullptr;
    bool maybe = false;  // ?.
    Value ev(Frame& f) override { Value b; return evCallee(f, &b); }
    Value evCallee(Frame& f, Value* self) override {
        *self = of->ev(f);
        if (maybe && self->nil()) return Value();
        if (key) return get(*self, key);
        return getBy(*self, by->ev(f));
    }
    void assign(Frame& f, const Value& v) override {
        const Value b = of->ev(f);
        if (key) set(b, key, v);
        else setBy(b, by->ev(f), v);
    }
};
struct Spread : Node { N of = nullptr; };
static void argsOf(const std::vector<N>& l, Frame& f, std::vector<Value>* out) {
    for (N x : l) {
        if (Spread* s = dynamic_cast<Spread*>(x)) { for (const Value& v : listOf(s->of->ev(f))) out->push_back(v); }
        else out->push_back(x->ev(f));
    }
}
static std::string source(N n);
struct Call : Node {
    N fn = nullptr;
    std::vector<N> args;
    bool spread = false, maybe = false;
    Value ev(Frame& f) override {
        Value self;
        const Value c = fn->evCallee(f, &self);
        if (maybe && c.nil()) return Value();
        if (!c.isObj() || c.o->k != K::Func) fail(source(fn) + " is not a function");
        if (spread || args.size() > 6) {
            std::vector<Value> a;
            argsOf(args, f, &a);
            return callFn(c, self, a.data(), int(a.size()));
        }
        Value a[6];  // on the stack: the collector sees them there
        for (size_t i = 0; i < args.size(); ++i) a[i] = args[i]->ev(f);
        return callFn(c, self, a, int(args.size()));
    }
};
struct New : Node {
    N fn = nullptr;
    std::vector<N> args;
    Value ev(Frame& f) override {
        const Value c = fn->ev(f);
        std::vector<Value> a;
        argsOf(args, f, &a);
        if (!c.isObj() || c.o->k != K::Func) fail(source(fn) + " is not a constructor");
        if (static_cast<Func*>(c.o)->nat) return callFn(c, Value(), a.data(), int(a.size()));
        const Value me(object());
        const Value r = callFn(c, me, a.data(), int(a.size()));
        return r.isObj() ? r : me;
    }
};
struct Template : Node {
    std::vector<Str*> text;
    std::vector<N> parts;
    Value ev(Frame& f) override {
        ustr o = text[0]->text();
        for (size_t i = 0; i < parts.size(); ++i) {
            const Value v = parts[i]->ev(f);
            if (v.isStr()) o += v.s->text(); else o += toStr(v);
            o += text[i + 1]->text();
        }
        return Value(str(std::move(o)));
    }
};
struct ArrayLit : Node {
    std::vector<N> l;
    Value ev(Frame& f) override { Arr* a = array(); argsOf(l, f, &a->a); return Value(a); }
    void assign(Frame& f, const Value& v) override;
    void declare(Scope* s) override;
};
struct Default : Node {  // x = 3 in a pattern or a parameter
    N to = nullptr, v = nullptr;
    void assign(Frame& f, const Value& x) override { to->assign(f, x.undef() ? v->ev(f) : x); }
    void declare(Scope* s) override { to->declare(s); }
};
struct Prop { Str* key = nullptr; N by = nullptr, v = nullptr; };
struct ObjectLit : Node {
    std::vector<Prop> l;  // neither key nor by: ...v
    Value ev(Frame& f) override {
        Obj* o = object();
        for (const Prop& x : l) {
            if (x.key) { o->put(x.key, x.v->ev(f)); continue; }
            if (x.by) { const Value k = x.by->ev(f); setBy(Value(o), k, x.v->ev(f)); continue; }
            const Value s = x.v->ev(f);
            if (s.isObj()) { if (s.o->k == K::Array) { int i = 0; for (const Value& y : static_cast<Arr*>(s.o)->a) setBy(Value(o), Value(i++), y); } for (Str* k : keysOf(s.o)) o->put(k, s.o->own(k)); }
        }
        return Value(o);
    }
    void assign(Frame& f, const Value& v) override {
        if (v.nil()) fail("Cannot destructure '" + say(v) + "' as it is " + say(v) + ".");
        std::vector<Str*> used;
        for (const Prop& x : l) {
            if (x.key) used.push_back(x.key), x.v->assign(f, get(v, x.key));
            else if (x.by) x.v->assign(f, getBy(v, x.by->ev(f)));
            else {
                Obj* rest = object();
                if (v.isObj()) for (Str* k : keysOf(v.o)) if (std::find(used.begin(), used.end(), k) == used.end()) rest->put(k, v.o->own(k));
                x.v->assign(f, Value(rest));
            }
        }
    }
    void declare(Scope* s) override { for (const Prop& x : l) x.v->declare(s); }
};
void ArrayLit::assign(Frame& f, const Value& v) {
    const std::vector<Value> from = listOf(v);
    for (size_t i = 0; i < l.size(); ++i) {
        if (!l[i]) continue;
        if (Spread* s = dynamic_cast<Spread*>(l[i])) {
            Arr* rest = array();
            for (size_t k = i; k < from.size(); ++k) rest->a.push_back(from[k]);
            s->of->assign(f, Value(rest));
            break;
        }
        l[i]->assign(f, i < from.size() ? from[i] : Value());
    }
}
void ArrayLit::declare(Scope* sc) {
    for (N x : l) {
        if (!x) continue;
        if (Spread* s = dynamic_cast<Spread*>(x)) s->of->declare(sc);
        else x->declare(sc);
    }
}
enum Op { kAdd, kSub, kMul, kDiv, kMod, kPow, kSame, kNotSame, kEq, kNotEq, kLt, kGt, kLe, kGe, kShl, kShr, kUshr, kAnd, kOr, kXor, kIn, kInstance, kAndAnd, kOrOr, kNullish, kNoOp };
static Value add(const Value& a, const Value& b) {
    if (a.t == T::Num && b.t == T::Num) return a.n + b.n;
    if (a.isStr() || b.isStr() || a.isObj() || b.isObj()) {
        Str *x = toS(a), *y = toS(b);
        if (!x->len) return Value(y);
        if (!y->len) return Value(x);
        if (x->len + y->len > 200) {
            Str* s = mk<Str>();
            s->l = x, s->r = y, s->len = x->len + y->len;
            return Value(s);
        }
        return Value(str(x->text() + y->text()));
    }
    return toNum(a) + toNum(b);
}
static Value arith(Op op, const Value& a, const Value& b) {
    switch (op) {
        case kAdd: return add(a, b);
        case kSub: return toNum(a) - toNum(b);
        case kMul: return toNum(a) * toNum(b);
        case kDiv: return toNum(a) / toNum(b);
        case kMod: return std::fmod(toNum(a), toNum(b));
        case kPow: return std::pow(toNum(a), toNum(b));
        case kSame: return Value::boolean(same(a, b));
        case kNotSame: return Value::boolean(!same(a, b));
        case kEq: return Value::boolean(loose(a, b));
        case kNotEq: return Value::boolean(!loose(a, b));
        case kLt: case kGt: case kLe: case kGe: {
            if (a.isStr() && b.isStr()) { const int c = a.s->text().compare(b.s->text()); return Value::boolean(op == kLt ? c < 0 : op == kGt ? c > 0 : op == kLe ? c <= 0 : c >= 0); }
            const double x = toNum(a), y = toNum(b);
            return Value::boolean(op == kLt ? x < y : op == kGt ? x > y : op == kLe ? x <= y : x >= y);
        }
        case kShl: return double(int32_t(uint32_t(toInt(a)) << (toInt(b) & 31)));
        case kShr: return double(toInt(a) >> (toInt(b) & 31));
        case kUshr: return double(uint32_t(toInt(a)) >> (toInt(b) & 31));
        case kAnd: return double(toInt(a) & toInt(b));
        case kOr: return double(toInt(a) | toInt(b));
        case kXor: return double(toInt(a) ^ toInt(b));
        case kIn: { Str* k = known(toS(a)); size_t i; return Value::boolean(b.isObj() && ((k && b.o->has(k)) || (b.o->k == K::Array && indexOf(toS(a), &i) && i < static_cast<Arr*>(b.o)->a.size()))); }
        default: return Value::boolean(false);
    }
}
struct Binary : Node {
    Op op = kNoOp;
    N a = nullptr, b = nullptr;
    Value ev(Frame& f) override {
        const Value x = a->ev(f);
        if (op == kAndAnd) return truthy(x) ? b->ev(f) : x;
        if (op == kOrOr) return truthy(x) ? x : b->ev(f);
        if (op == kNullish) return x.nil() ? b->ev(f) : x;
        return arith(op, x, b->ev(f));
    }
};
struct Unary : Node {
    char op = 0;  // ! - + ~ t(ypeof) d(elete) v(oid)
    N a = nullptr;
    Value ev(Frame& f) override {
        if (op == 't') {
            if (Name* n = dynamic_cast<Name*>(a)) if (!n->find()) return Value(str("undefined"));
            const Value v = a->ev(f);
            return Value(str(v.t == T::Undef ? "undefined" : v.t == T::Bool ? "boolean" : v.t == T::Num ? "number" : v.t == T::Str ? "string" : v.t == T::Obj && v.o->k == K::Func ? "function" : "object"));
        }
        if (op == 'd') {
            if (Member* m = dynamic_cast<Member*>(a)) {
                const Value b = m->of->ev(f);
                Str* k = m->key ? m->key : known(toS(m->by->ev(f)));
                if (b.isObj() && k) b.o->drop(k);
            }
            return Value::boolean(true);
        }
        const Value v = a->ev(f);
        switch (op) {
            case '!': return Value::boolean(!truthy(v));
            case '-': return -toNum(v);
            case '+': return toNum(v);
            case '~': return double(~toInt(v));
            default: return Value();
        }
    }
};
struct Update : Node {  // ++ and --
    N a = nullptr;
    double by = 1;
    bool first = false;
    Value ev(Frame& f) override {
        const double was = toNum(a->ev(f));
        a->assign(f, Value(was + by));
        return first ? was + by : was;
    }
};
struct Assign : Node {
    Op op = kNoOp;
    N to = nullptr, v = nullptr;
    Value ev(Frame& f) override {
        if (op == kNoOp) { const Value x = v->ev(f); to->assign(f, x); return x; }
        const Value was = to->ev(f);
        if ((op == kAndAnd && !truthy(was)) || (op == kOrOr && truthy(was)) || (op == kNullish && !was.nil())) return was;
        const Value x = op == kAndAnd || op == kOrOr || op == kNullish ? v->ev(f) : arith(op, was, v->ev(f));
        to->assign(f, x);
        return x;
    }
};
struct Cond : Node {
    N c = nullptr, a = nullptr, b = nullptr;
    Value ev(Frame& f) override { return truthy(c->ev(f)) ? a->ev(f) : b->ev(f); }
};
struct Seq : Node {
    std::vector<N> l;
    Value ev(Frame& f) override { Value v; for (N x : l) v = x->ev(f); return v; }
};
struct Await : Node {
    N a = nullptr;
    Value ev(Frame& f) override { const Value v = a->ev(f); return await(v); }
};
struct RegexLit : Node {
    ustr src, flags;
    std::shared_ptr<re::Prog> prog;
    Value ev(Frame&) override;
};
// statements
struct Var : Node {
    std::vector<std::pair<N, N>> l;
    bool keeps = false;  // var: without a value it stays as it was
    Flow ex(Frame& f) override { for (auto& x : l) if (x.second || !keeps) x.first->assign(f, x.second ? x.second->ev(f) : Value()); return kOn; }
};
struct Block : Node {
    Scope* scope = nullptr;
    std::vector<N> l;
    std::vector<FnDecl*> hoisted;
    Flow ex(Frame& f) override {
        Env* const was = f.env;
        f.env = enter(scope, was);
        struct Back { Frame& f; Env* e; ~Back() { f.env = e; } } back{f, was};
        hoist(hoisted, f);
        return runAll(l, f);
    }
};
struct If : Node {
    N c = nullptr, a = nullptr, b = nullptr;
    Flow ex(Frame& f) override { return truthy(c->ev(f)) ? a->ex(f) : b ? b->ex(f) : kOn; }
};
struct For : Node {  // for, while, do
    Scope* scope = nullptr;
    N init = nullptr, c = nullptr, step = nullptr, body = nullptr;
    bool after = false;
    Flow ex(Frame& f) override {
        Env* const was = f.env;
        f.env = enter(scope, was);
        struct Back { Frame& f; Env* e; ~Back() { f.env = e; } } back{f, was};
        if (init) init->ex(f);
        for (bool first = true;; first = false) {
            if (!(after && first) && c && !truthy(c->ev(f))) break;
            const Flow w = body->ex(f);
            if (w == kReturn) return w;
            if (w == kBreak) break;
            if (scope->real()) {  // each round has names of its own: a function made in one keeps them
                Env* e = mk<Env>();
                e->up = f.env->up, e->v = f.env->v;
                f.env = e;
            }
            if (step) step->ev(f);
        }
        return kOn;
    }
};
struct ForOf : Node {
    Scope* scope = nullptr;
    N to = nullptr, of = nullptr, body = nullptr;
    bool keys = false;  // for (... in ...)
    Flow ex(Frame& f) override {
        const Value v = of->ev(f);
        std::vector<Value> l;
        if (!keys) l = listOf(v);
        else if (v.isObj()) {
            if (v.o->k == K::Array) for (size_t i = 0; i < static_cast<Arr*>(v.o)->a.size(); ++i) l.push_back(Value(str(fromDigits(double(i)))));
            for (Str* k : keysOf(v.o)) l.push_back(Value(k));
        }
        Arr* hold = array();  // (something in the body may wait: the list must stay)
        hold->a = std::move(l);
        Env* const was = f.env;
        struct Back { Frame& f; Env* e; ~Back() { f.env = e; } } back{f, was};
        for (size_t i = 0; i < hold->a.size(); ++i) {
            f.env = enter(scope, was);
            to->assign(f, hold->a[i]);
            const Flow w = body->ex(f);
            if (w == kReturn) return w;
            if (w == kBreak) break;
        }
        return kOn;
    }
};
struct Jump : Node {
    Flow w = kOn;
    N v = nullptr;
    Flow ex(Frame& f) override { if (w == kReturn) f.ret = v ? v->ev(f) : Value(); return w; }
};
struct ThrowS : Node {
    N v = nullptr;
    Flow ex(Frame& f) override { throw Throw{v->ev(f)}; }
};
struct Try : Node {
    N body = nullptr, handler = nullptr, last = nullptr, name = nullptr;
    Scope* scope = nullptr;
    Flow ex(Frame& f) override {
        Env* const was = f.env;
        Flow w = kOn;
        bool bad = false;
        Value err;
        const auto guarded = [&](auto&& run) {
            try { w = run(); } catch (const Throw& t) { bad = true, err = t.v, f.env = was; }
        };
        guarded([&] { return body->ex(f); });
        if (bad && handler) {
            bad = false;
            guarded([&] {  // (outside of the C++ handler: it may wait)
                f.env = enter(scope, was);
                if (name) name->assign(f, err);
                const Flow x = handler->ex(f);
                f.env = was;
                return x;
            });
        }
        if (last) { const Flow x = last->ex(f); if (x) return x; }
        if (bad) throw Throw{err};
        return w;
    }
};
struct Switch : Node {
    N v = nullptr;
    Scope* scope = nullptr;
    std::vector<std::pair<N, std::vector<N>>> l;  // no test: default
    Flow ex(Frame& f) override {
        const Value x = v->ev(f);
        Env* const was = f.env;
        f.env = enter(scope, was);
        struct Back { Frame& f; Env* e; ~Back() { f.env = e; } } back{f, was};
        size_t at = l.size();
        for (size_t i = 0; i < l.size() && at == l.size(); ++i) if (l[i].first && same(x, l[i].first->ev(f))) at = i;
        for (size_t i = 0; i < l.size() && at == l.size(); ++i) if (!l[i].first) at = i;
        for (; at < l.size(); ++at) if (const Flow w = runAll(l[at].second, f)) return w == kBreak ? kOn : w;
        return kOn;
    }
};
static std::string source(N n) {
    if (Name* x = dynamic_cast<Name*>(n)) return utf8(x->s->text());
    if (Member* m = dynamic_cast<Member*>(n)) return source(m->of) + (m->key ? "." + utf8(m->key->text()) : "[...]");
    return "(intermediate value)";
}

// ---- reading ---------------------------------------------------------------------------------------------------------
enum class Tk : uint8_t { End, Num, Str, Name, Punct, Regex, Template };
struct Token {
    Tk t = Tk::End;
    bool nl = false;  // a new line before it
    int line = 0;
    double n = 0;
    ustr s, flags;
    std::vector<ustr> text;
    std::vector<std::vector<Token>> parts;
    bool is(const char* w) const {
        if (t != Tk::Punct && t != Tk::Name) return false;
        size_t i = 0;
        for (; w[i]; ++i) if (i >= s.size() || s[i] != static_cast<unsigned char>(w[i])) return false;
        return i == s.size();
    }
};
static bool nameChar(char16_t c, bool first) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || c > 0x7F || (!first && c >= '0' && c <= '9'); }
struct Lexer {
    const ustr& s;
    const char* file;
    size_t i = 0;
    int line = 1;
    Lexer(const ustr& text, const char* f) : s(text), file(f) {}
    [[noreturn]] void bad(const std::string& why) { fail("SyntaxError: " + why + " (" + file + " line " + std::to_string(line) + ")"); }
    char16_t at(size_t k) const { return k < s.size() ? s[k] : u'\0'; }
    void escape(ustr* o) {  // behind a backslash
        const char16_t c = at(i++);
        const auto hex = [&](int n) { uint32_t u = 0; for (int k = 0; k < n; ++k) { const char16_t h = at(i++); u = u * 16 + uint32_t(h <= '9' ? h - '0' : (h | 32) - 'a' + 10); } return u; };
        switch (c) {
            case 'n': *o += u'\n'; break;
            case 't': *o += u'\t'; break;
            case 'r': *o += u'\r'; break;
            case 'b': *o += u'\b'; break;
            case 'f': *o += u'\f'; break;
            case 'v': *o += u'\v'; break;
            case '0': *o += u'\0'; break;
            case 'x': *o += char16_t(hex(2)); break;
            case 'u':
                if (at(i) == '{') {
                    uint32_t u = 0;
                    for (++i; at(i) != '}' && i < s.size(); ++i) u = u * 16 + uint32_t(at(i) <= '9' ? at(i) - '0' : (at(i) | 32) - 'a' + 10);
                    ++i;
                    if (u < 0x10000) *o += char16_t(u); else u -= 0x10000, *o += char16_t(0xD800 + (u >> 10)), *o += char16_t(0xDC00 + (u & 0x3FF));
                } else *o += char16_t(hex(4));
                break;
            case '\r': if (at(i) == '\n') ++i; ++line; break;
            case '\n': ++line; break;
            default: *o += c;
        }
    }
    std::vector<Token> all(bool inner) {  // inner: up to the } that ends a ${...}
        std::vector<Token> out;
        int braces = 0;
        for (;;) {
            bool nl = false;
            for (;;) {
                const char16_t c = at(i);
                if (c == '\n') nl = true, ++line, ++i;
                else if (i < s.size() && space(c)) ++i;
                else if (c == '/' && at(i + 1) == '/') while (i < s.size() && s[i] != '\n') ++i;
                else if (c == '/' && at(i + 1) == '*') { for (i += 2; i < s.size() && !(s[i] == '*' && at(i + 1) == '/'); ++i) if (s[i] == '\n') nl = true, ++line; i += 2; }
                else break;
            }
            Token t;
            t.nl = nl, t.line = line;
            if (i >= s.size()) { if (inner) bad("a ${ without its end"); out.push_back(t); return out; }
            const char16_t c = s[i];
            if (nameChar(c, true)) { const size_t a = i; while (i < s.size() && nameChar(s[i], false)) ++i; t.t = Tk::Name, t.s = s.substr(a, i - a); }
            else if ((c >= '0' && c <= '9') || (c == '.' && at(i + 1) >= '0' && at(i + 1) <= '9')) {
                const size_t a = i;
                std::string d;
                if (c == '0' && (at(i + 1) | 32) == 'x') { for (i += 2; (at(i) >= '0' && at(i) <= '9') || ((at(i) | 32) >= 'a' && (at(i) | 32) <= 'f'); ++i) {} for (size_t k = a; k < i; ++k) d += char(s[k]); t.n = double(strtoull(d.c_str() + 2, nullptr, 16)); }
                else {
                    for (; i < s.size(); ++i) {
                        const char16_t x = s[i];
                        if (x == '_') continue;
                        if (!((x >= '0' && x <= '9') || x == '.' || ((x == 'e' || x == 'E') && i > a) || ((x == '+' || x == '-') && (d.back() | 32) == 'e'))) break;
                        d += char(x);
                    }
                    std::from_chars(d.data(), d.data() + d.size(), t.n);
                }
                t.t = Tk::Num;
            } else if (c == '"' || c == '\'') {
                ++i, t.t = Tk::Str;
                while (at(i) != c) {
                    if (i >= s.size() || s[i] == '\n') bad("a text without its end");
                    if (s[i] == '\\') ++i, escape(&t.s);
                    else t.s += s[i++];
                }
                ++i;
            } else if (c == '`') {
                ++i, t.t = Tk::Template;
                ustr part;
                for (;;) {
                    if (i >= s.size()) bad("a ` without its end");
                    if (s[i] == '`') { ++i; break; }
                    if (s[i] == '$' && at(i + 1) == '{') { i += 2, t.text.push_back(part), part.clear(), t.parts.push_back(all(true)); continue; }
                    if (s[i] == '\\') { ++i, escape(&part); continue; }
                    if (s[i] == '\n') ++line;
                    if (s[i] == '\r' && at(i + 1) == '\n') { ++i; continue; }  // (a line's end is \n in a template, however the file was saved)
                    part += s[i++];
                }
                t.text.push_back(part);
            } else if (c == '/' && regexHere(out)) {
                size_t k = i + 1;
                bool cls = false;
                for (; k < s.size() && (cls || s[k] != '/'); ++k) { if (s[k] == '\n') bad("a regular expression without its end"); if (s[k] == '\\') ++k; else if (s[k] == '[') cls = true; else if (s[k] == ']') cls = false; }
                t.t = Tk::Regex, t.s = s.substr(i + 1, k - i - 1);
                const size_t a = ++k;
                while (nameChar(at(k), false) && k < s.size()) ++k;
                t.flags = s.substr(a, k - a), i = k;
            } else {
                static const char* const kAll[] = {">>>=", "...", "===", "!==", "**=", "<<=", ">>=", ">>>", "&&=", "||=", "??=", "=>", "==", "!=", "<=", ">=", "&&", "||", "??", "?.", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "**"};
                t.t = Tk::Punct;
                for (const char* p : kAll) {
                    const size_t n = strlen(p);
                    bool is = true;
                    for (size_t k = 0; k < n && is; ++k) is = at(i + k) == static_cast<unsigned char>(p[k]);
                    if (is && !(p[0] == '?' && p[1] == '.' && at(i + 2) >= '0' && at(i + 2) <= '9')) { t.s = s.substr(i, n); break; }
                }
                if (t.s.empty()) { if (!strchr("{}()[];,<>+-*/%&|^!~?:=.", int(c < 128 ? c : 1)) ) bad("a character that isn't known here"); t.s = ustr(1, c); }
                i += t.s.size();
                if (inner && t.s == u"{") ++braces;
                if (inner && t.s == u"}" && braces-- == 0) { Token e; e.line = line; out.push_back(e); return out; }
            }
            out.push_back(std::move(t));
        }
    }
    static bool regexHere(const std::vector<Token>& l) {
        if (l.empty()) return true;
        const Token& p = l.back();
        if (p.t == Tk::Num || p.t == Tk::Str || p.t == Tk::Template || p.t == Tk::Regex) return false;
        if (p.t == Tk::Name) { for (const char* w : {"return", "typeof", "case", "in", "of", "delete", "void", "throw", "new", "else", "do", "await"}) if (p.is(w)) return true; return false; }
        return !(p.is(")") || p.is("]") || p.is("}"));
    }
};
struct Parser {
    std::vector<Token> own;
    const std::vector<Token>* t;
    size_t i = 0;
    Scope* sc;       // where names are made now
    const char* file;
    bool async = false;
    template <class X> X* nd() { auto x = std::make_unique<X>(); X* p = x.get(); p->line = cur().line; in().nodes.push_back(std::move(x)); return p; }
    Scope* open(bool fn = false) { in().scopes.push_back(std::make_unique<Scope>()); Scope* s = in().scopes.back().get(); s->up = sc, s->fn = fn; return sc = s; }
    const Token& cur() const { return (*t)[i]; }
    const Token& peek(size_t n = 1) const { return (*t)[std::min(i + n, t->size() - 1)]; }
    bool is(const char* w) const { return cur().is(w); }
    bool eat(const char* w) { if (!is(w)) return false; ++i; return true; }
    [[noreturn]] void bad(const std::string& why) { fail("SyntaxError: " + why + " (" + file + " line " + std::to_string(cur().line) + ", at \"" + utf8(cur().s) + "\")"); }
    void need(const char* w) { if (!eat(w)) bad(std::string("a ") + w + " is missing"); }
    void semi() { if (eat(";") || is("}") || cur().t == Tk::End || cur().nl) return; bad("a ; is missing"); }
    Name* name() {
        if (cur().t != Tk::Name) bad("a name is missing");
        Name* n = nd<Name>();
        n->s = atom(std::u16string_view(cur().s)), n->sc = sc, ++i;
        return n;
    }
    Lit* lit(Value v) { Lit* l = nd<Lit>(); l->v = v; return l; }

    N pattern() {  // a name or a pattern, with "= default"
        N p;
        if (eat("[")) {
            ArrayLit* a = nd<ArrayLit>();
            while (!eat("]")) {
                if (eat(",")) { a->l.push_back(nullptr); continue; }
                if (eat("...")) { Spread* s = nd<Spread>(); s->of = pattern(); a->l.push_back(s); }
                else a->l.push_back(pattern());
                if (!is("]")) need(",");
            }
            p = a;
        } else if (eat("{")) {
            ObjectLit* o = nd<ObjectLit>();
            while (!eat("}")) {
                Prop x;
                if (eat("...")) x.v = pattern();
                else {
                    if (eat("[")) x.by = assign(), need("]");
                    else x.key = atom(std::u16string_view(cur().s));
                    if (x.by || peek().is(":")) { if (!x.by) ++i; need(":"); x.v = pattern(); }
                    else { x.v = name(); if (eat("=")) { Default* d = nd<Default>(); d->to = x.v, d->v = assign(), x.v = d; } }
                }
                o->l.push_back(x);
                if (!is("}")) need(",");
            }
            p = o;
        } else p = name();
        if (eat("=")) { Default* d = nd<Default>(); d->to = p, d->v = assign(); return d; }
        return p;
    }
    FnNode* function(bool isAsync, bool arrow) {  // from its parameters on
        Scope* const was = sc;
        const bool wasAsync = async;
        async = isAsync;
        FnNode* f = nd<FnNode>();
        f->scope = open(true), f->arrow = arrow, f->async = isAsync;
        if (arrow && cur().t == Tk::Name) f->params.push_back(name());
        else {
            need("(");
            while (!eat(")")) {
                if (eat("...")) { Rest* r = nd<Rest>(); r->to = pattern(); RestTo* x = nd<RestTo>(); x->to = r->to; f->params.push_back(x); }
                else f->params.push_back(pattern());
                if (!is(")")) need(",");
            }
        }
        for (N p : f->params) p->declare(f->scope);
        if (arrow) need("=>");
        if (arrow && !is("{")) f->expr = assign();
        else { need("{"); statements(&f->body, &f->hoisted); need("}"); }
        sc = was, async = wasAsync;
        return f;
    }
    struct RestTo : Rest {
        void assign(Frame& f, const Value& v) override { to->assign(f, v); }
        void declare(Scope* s) override { to->declare(s); }
    };
    bool arrowHere() const {  // at a "(": are these the parameters of an arrow function?
        int d = 0;
        for (size_t k = i; k < t->size(); ++k) {
            const Token& x = (*t)[k];
            if (x.t != Tk::Punct) continue;
            if (x.is("(") || x.is("[") || x.is("{")) ++d;
            else if (x.is(")") || x.is("]") || x.is("}")) { if (!--d) return k + 1 < t->size() && (*t)[k + 1].is("=>"); }
        }
        return false;
    }
    N expr() {
        N a = assign();
        if (!is(",")) return a;
        Seq* s = nd<Seq>();
        s->l.push_back(a);
        while (eat(",")) s->l.push_back(assign());
        return s;
    }
    N assign() {
        if (cur().t == Tk::Name) {
            if (is("async") && !peek().nl) {
                if (peek().is("function")) { i += 2; if (cur().t == Tk::Name) ++i; return function(true, false); }
                if (peek().t == Tk::Name && peek(2).is("=>")) { ++i; return function(true, true); }
                if (peek().is("(")) { ++i; if (arrowHere()) return function(true, true); --i; }
            }
            if (peek().is("=>")) return function(false, true);
        } else if (is("(") && arrowHere()) return function(false, true);
        N a = cond();
        static const std::pair<const char*, Op> kOps[] = {{"=", kNoOp}, {"+=", kAdd}, {"-=", kSub}, {"*=", kMul}, {"/=", kDiv}, {"%=", kMod}, {"**=", kPow}, {"<<=", kShl}, {">>=", kShr}, {">>>=", kUshr},
            {"&=", kAnd}, {"|=", kOr}, {"^=", kXor}, {"&&=", kAndAnd}, {"||=", kOrOr}, {"??=", kNullish}};
        if (cur().t == Tk::Punct)
            for (const auto& o : kOps)
                if (is(o.first)) {
                    Assign* x = nd<Assign>();
                    ++i, x->op = o.second, x->to = a, x->v = assign();
                    return x;
                }
        return a;
    }
    N cond() {
        N a = binary(0);
        if (!eat("?")) return a;
        Cond* c = nd<Cond>();
        c->c = a, c->a = assign();
        need(":");
        c->b = assign();
        return c;
    }
    int level(Op* op) const {
        static const struct { const char* s; Op op; int level; } kAll[] = {{"??", kNullish, 1}, {"||", kOrOr, 1}, {"&&", kAndAnd, 2}, {"|", kOr, 3}, {"^", kXor, 4}, {"&", kAnd, 5}, {"===", kSame, 6}, {"!==", kNotSame, 6},
            {"==", kEq, 6}, {"!=", kNotEq, 6}, {"<", kLt, 7}, {">", kGt, 7}, {"<=", kLe, 7}, {">=", kGe, 7}, {"in", kIn, 7}, {"instanceof", kInstance, 7}, {"<<", kShl, 8}, {">>", kShr, 8}, {">>>", kUshr, 8},
            {"+", kAdd, 9}, {"-", kSub, 9}, {"*", kMul, 10}, {"/", kDiv, 10}, {"%", kMod, 10}, {"**", kPow, 11}};
        if (cur().t != Tk::Punct && !is("in") && !is("instanceof")) return 0;
        for (const auto& x : kAll) if (is(x.s)) { *op = x.op; return x.level; }
        return 0;
    }
    N binary(int least) {
        N a = unary();
        for (;;) {
            Op op = kNoOp;
            const int l = level(&op);
            if (!l || l <= least) return a;
            Binary* b = nd<Binary>();
            ++i, b->op = op, b->a = a, b->b = binary(op == kPow ? l - 1 : l);
            a = b;
        }
    }
    N unary() {
        static const std::pair<const char*, char> kAll[] = {{"!", '!'}, {"-", '-'}, {"+", '+'}, {"~", '~'}, {"typeof", 't'}, {"delete", 'd'}, {"void", 'v'}};
        if (cur().t == Tk::Punct || cur().t == Tk::Name) {
            for (const auto& o : kAll) if (is(o.first)) { Unary* u = nd<Unary>(); ++i, u->op = o.second, u->a = unary(); return u; }
            if (is("++") || is("--")) { Update* u = nd<Update>(); u->by = is("++") ? 1 : -1, u->first = true, ++i, u->a = unary(); return u; }
            if (async && is("await")) { Await* w = nd<Await>(); ++i, w->a = unary(); return w; }
        }
        N a = postfix();
        if ((is("++") || is("--")) && !cur().nl) { Update* u = nd<Update>(); u->by = is("++") ? 1 : -1, u->a = a, ++i; return u; }
        return a;
    }
    void arguments(std::vector<N>* out, bool* spread) {
        while (!eat(")")) {
            if (eat("...")) { Spread* s = nd<Spread>(); s->of = assign(); out->push_back(s); if (spread) *spread = true; }
            else out->push_back(assign());
            if (!is(")")) need(",");
        }
    }
    N postfix() {
        N a = nullptr;
        if (eat("new")) {
            New* n = nd<New>();
            N c = name();
            while (eat(".")) { Member* m = nd<Member>(); m->of = c, m->key = atom(std::u16string_view(cur().s)), ++i, c = m; }
            n->fn = c;
            if (eat("(")) arguments(&n->args, nullptr);
            a = n;
        } else a = primary();
        for (;;) {
            if (cur().t == Tk::Template) bad("a tagged template isn't known here");
            const bool maybe = eat("?.");
            if (maybe ? cur().t == Tk::Name : eat(".")) {
                Member* m = nd<Member>();
                m->of = a, m->maybe = maybe, m->key = atom(std::u16string_view(cur().s)), ++i, a = m;
            } else if (eat("[")) { Member* m = nd<Member>(); m->of = a, m->maybe = maybe, m->by = expr(), a = m; need("]"); }
            else if (eat("(")) { Call* c = nd<Call>(); c->fn = a, c->maybe = maybe, a = c; arguments(&c->args, &c->spread); }
            else if (maybe) bad("something is missing behind ?.");
            else return a;
        }
    }
    N primary() {
        const Token& k = cur();
        switch (k.t) {
            case Tk::Num: ++i; return lit(Value(k.n));
            case Tk::Str: ++i; return lit(Value(atom(std::u16string_view(k.s))));
            case Tk::Regex: { RegexLit* r = nd<RegexLit>(); r->src = k.s, r->flags = k.flags, ++i; return r; }
            case Tk::Template: {
                Template* x = nd<Template>();
                for (const ustr& s : k.text) x->text.push_back(atom(std::u16string_view(s)));
                for (const auto& l : k.parts) {
                    Parser p;
                    p.t = &l, p.sc = sc, p.file = file, p.async = async;
                    x->parts.push_back(p.expr());
                    if (p.cur().t != Tk::End) p.bad("too much in a ${}");
                }
                ++i;
                return x;
            }
            case Tk::Name:
                if (eat("true")) return lit(Value::boolean(true));
                if (eat("false")) return lit(Value::boolean(false));
                if (eat("null")) return lit(Value::null());
                if (eat("undefined")) return lit(Value());
                if (eat("this")) return nd<This>();
                if (eat("function")) { if (cur().t == Tk::Name) ++i; return function(false, false); }
                if (is("class") || is("super") || is("yield") || is("import")) bad("not known here");
                return name();
            case Tk::Punct:
                if (eat("(")) { N e = expr(); need(")"); return e; }
                if (eat("[")) {
                    ArrayLit* a = nd<ArrayLit>();
                    while (!eat("]")) {
                        if (is(",")) { ++i; a->l.push_back(lit(Value())); continue; }
                        if (eat("...")) { Spread* s = nd<Spread>(); s->of = assign(); a->l.push_back(s); }
                        else a->l.push_back(assign());
                        if (!is("]")) need(",");
                    }
                    return a;
                }
                if (eat("{")) {
                    ObjectLit* o = nd<ObjectLit>();
                    while (!eat("}")) {
                        Prop x;
                        if (eat("...")) x.v = assign();
                        else if (eat("[")) { x.by = assign(); need("]"), need(":"); x.v = assign(); }
                        else {
                            const bool word = cur().t == Tk::Name;
                            if (!word && cur().t != Tk::Str && cur().t != Tk::Num) bad("a name is missing");
                            if (word && is("async") && !peek().is(":") && !peek().is(",") && !peek().is("}") && !peek().is("(")) { ++i, x.key = atom(std::u16string_view(cur().s)), ++i, x.v = function(true, false); }
                            else {
                                x.key = cur().t == Tk::Num ? atom(std::u16string_view(fromDigits(cur().n))) : atom(std::u16string_view(cur().s));
                                if (peek().is(":")) { i += 2, x.v = assign(); }
                                else if (peek().is("(")) { ++i, x.v = function(false, false); }
                                else if (word) { x.v = name(); if (eat("=")) { Default* d = nd<Default>(); d->to = x.v, d->v = assign(), x.v = d; } }
                                else bad("a : is missing");
                            }
                        }
                        o->l.push_back(x);
                        if (!is("}")) need(",");
                    }
                    return o;
                }
                break;
            default: break;
        }
        bad("something is missing");
    }
    Scope* fnScope() const { Scope* s = sc; while (!s->fn && !s->global) s = s->up; return s; }
    N declaration() {  // behind const, let, var
        Var* v = nd<Var>();
        const bool var = is("var");
        v->keeps = var, ++i;
        do {
            N p;
            // a pattern takes "= x" as its default: here it's what it is made with
            const size_t from = i;
            p = pattern();
            N val = nullptr;
            if (Default* d = dynamic_cast<Default*>(p)) p = d->to, val = d->v;
            (void)from;
            p->declare(var ? fnScope() : sc);
            v->l.emplace_back(p, val);
        } while (eat(","));
        return v;
    }
    void statements(std::vector<N>* out, std::vector<FnDecl*>* hoisted) {
        while (!is("}") && cur().t != Tk::End) {
            const bool as = is("async") && peek().is("function") && peek(2).t == Tk::Name;
            if (as || (is("function") && peek().t == Tk::Name)) {
                i += as ? 2 : 1;
                FnDecl* d = nd<FnDecl>();
                Name* n = name();
                n->declare(sc);
                d->name = n, d->fn = function(as, false);
                hoisted->push_back(d);
                continue;
            }
            out->push_back(statement());
        }
    }
    N block() {
        Scope* const was = sc;
        Block* b = nd<Block>();
        b->scope = open();
        statements(&b->l, &b->hoisted);
        need("}");
        sc = was;
        return b;
    }
    N statement() {
        if (eat("{")) return block();
        if (eat(";")) return nd<Seq>();
        if (cur().t == Tk::Name) {
            if ((is("const") || is("let") || is("var")) && (peek().t == Tk::Name || peek().is("[") || peek().is("{"))) { N v = declaration(); semi(); return v; }
            if (eat("if")) {
                If* x = nd<If>();
                need("("), x->c = expr(), need(")"), x->a = statement();
                if (eat("else")) x->b = statement();
                return x;
            }
            if (eat("for")) return loop();
            if (eat("while")) { Scope* const was = sc; For* x = nd<For>(); x->scope = open(); need("("), x->c = expr(), need(")"), x->body = statement(), sc = was; return x; }
            if (eat("do")) { Scope* const was = sc; For* x = nd<For>(); x->scope = open(), x->after = true, x->body = statement(); need("while"), need("("), x->c = expr(), need(")"), sc = was; eat(";"); return x; }
            if (is("return") || is("break") || is("continue")) {
                Jump* j = nd<Jump>();
                j->w = is("return") ? kReturn : is("break") ? kBreak : kContinue, ++i;
                if (j->w == kReturn && !is(";") && !is("}") && !cur().nl && cur().t != Tk::End) j->v = expr();
                semi();
                return j;
            }
            if (eat("throw")) { ThrowS* x = nd<ThrowS>(); x->v = expr(); semi(); return x; }
            if (eat("try")) {
                Try* x = nd<Try>();
                need("{"), x->body = block();
                if (eat("catch")) {
                    Scope* const was = sc;
                    x->scope = open();
                    if (eat("(")) { x->name = pattern(); x->name->declare(sc); need(")"); }
                    need("{"), x->handler = block(), sc = was;
                }
                if (eat("finally")) need("{"), x->last = block();
                return x;
            }
            if (eat("switch")) {
                Scope* const was = sc;
                Switch* x = nd<Switch>();
                need("("), x->v = expr(), need(")"), need("{"), x->scope = open();
                std::vector<FnDecl*> none;
                while (!eat("}")) {
                    x->l.emplace_back();
                    if (eat("default")) {} else { need("case"); x->l.back().first = expr(); }
                    need(":");
                    while (!is("case") && !is("default") && !is("}")) x->l.back().second.push_back(statement());
                }
                sc = was;
                return x;
            }
        }
        N e = expr();
        semi();
        return e;
    }
    N loop() {  // behind "for"
        Scope* const was = sc;
        need("(");
        Scope* const mine = open();
        N init = nullptr;
        if (is("const") || is("let") || is("var")) {
            // for (const x of list): a pattern without a value, then "of" or "in"
            const size_t from = i;
            ++i;
            N p = nullptr;
            if (cur().t == Tk::Name || is("[") || is("{")) p = patternOnly();
            if (p && (is("of") || is("in"))) {
                ForOf* x = nd<ForOf>();
                x->keys = is("in"), ++i;
                p->declare(mine);
                x->scope = mine, x->to = p;
                sc = was;  // the list is looked up outside
                x->of = expr();
                need(")"), sc = mine, x->body = statement(), sc = was;
                return x;
            }
            i = from;
            init = declaration();
        } else if (!is(";")) init = expr();
        need(";");
        For* x = nd<For>();
        x->scope = mine, x->init = init;
        if (!is(";")) x->c = expr();
        need(";");
        if (!is(")")) x->step = expr();
        need(")"), x->body = statement(), sc = was;
        return x;
    }
    N patternOnly() {  // a pattern, without looking for a "="
        if (cur().t == Tk::Name) return name();
        return pattern();
    }
};

// ---- regular expressions ---------------------------------------------------------------------------------------------
static Regex* regex(const ustr& src, const ustr& flags) {
    Regex* r = mk<Regex>();
    r->src = src, r->flags = flags;
    std::string why;
    if (!re::compile(src, flags, &r->prog, &why)) fail("SyntaxError: /" + utf8(src) + "/: " + why);
    r->put(in().lastIndex, Value(0));
    return r;
}
Value RegexLit::ev(Frame&) {
    if (!prog) { prog = std::make_shared<re::Prog>(); std::string why; if (!re::compile(src, flags, prog.get(), &why)) fail("SyntaxError: /" + utf8(src) + "/: " + why); }
    Regex* r = mk<Regex>();
    r->src = src, r->flags = flags, r->prog = *prog;
    r->put(in().lastIndex, Value(0));
    return Value(r);
}
static Value groupsOf(const ustr& s, const std::vector<int>& m) {
    Arr* a = array();
    for (size_t k = 0; k + 1 < m.size(); k += 2) a->a.push_back(m[k] < 0 || m[k + 1] < 0 ? Value() : Value(str(s.substr(size_t(m[k]), size_t(m[k + 1] - m[k])))));
    a->put(in().index, Value(m[0]));
    return Value(a);
}
static Value execRe(Regex* r, const Value& sv) {
    const ustr& s = toS(sv)->text();
    const bool global = r->flags.find(u'g') != ustr::npos;
    size_t from = global ? size_t(std::max(0.0, toNum(r->own(in().lastIndex)))) : 0;
    std::vector<int> m;
    if (from > s.size() || !re::search(r->prog, s, from, &m)) { if (global) r->put(in().lastIndex, Value(0)); return Value::null(); }
    if (global) r->put(in().lastIndex, Value(m[1]));
    return groupsOf(s, m);
}
static ustr expand(const ustr& to, const ustr& s, const std::vector<int>& m) {  // $& $1 $$
    ustr o;
    for (size_t i = 0; i < to.size(); ++i) {
        if (to[i] != '$' || i + 1 >= to.size()) { o += to[i]; continue; }
        const char16_t c = to[i + 1];
        if (c == '$') o += u'$', ++i;
        else if (c == '&') o.append(s, size_t(m[0]), size_t(m[1] - m[0])), ++i;
        else if (c >= '1' && c <= '9' && size_t(c - '0') * 2 + 1 < m.size()) { const size_t k = size_t(c - '0') * 2; if (m[k] >= 0) o.append(s, size_t(m[k]), size_t(m[k + 1] - m[k])); ++i; }
        else o += u'$';
    }
    return o;
}
static Value replace(const Value& self, const Value& what, const Value& with, bool all) {
    const ustr s = toS(self)->text();
    const bool fn = with.isObj() && with.o->k == K::Func;
    const ustr to = fn ? ustr() : toStr(with);
    ustr o;
    size_t from = 0, copied = 0;
    Regex* const r = what.isObj() && what.o->k == K::Regex ? static_cast<Regex*>(what.o) : nullptr;
    const ustr find = r ? ustr() : toStr(what);
    const bool global = r ? r->flags.find(u'g') != ustr::npos : all;
    for (;;) {
        std::vector<int> m;
        if (r) { if (from > s.size() || !re::search(r->prog, s, from, &m)) break; }
        else {
            const size_t k = from > s.size() ? ustr::npos : s.find(find, from);
            if (k == ustr::npos) break;
            m = {int(k), int(k + find.size())};
        }
        o.append(s, copied, size_t(m[0]) - copied);
        if (fn) {
            std::vector<Value> a;
            for (size_t k = 0; k + 1 < m.size(); k += 2) a.push_back(m[k] < 0 ? Value() : Value(str(s.substr(size_t(m[k]), size_t(m[k + 1] - m[k])))));
            a.push_back(Value(m[0])), a.push_back(Value(toS(self)));
            o += toStr(callFn(with, Value(), a.data(), int(a.size())));
        } else o += expand(to, s, m);
        copied = size_t(m[1]);
        from = m[1] == m[0] ? size_t(m[1]) + 1 : size_t(m[1]);
        if (!global) break;
    }
    if (!copied && o.empty() && from == 0) return Value(toS(self));
    o.append(s, std::min(copied, s.size()), ustr::npos);
    return Value(str(std::move(o)));
}

// ---- JSON ------------------------------------------------------------------------------------------------------------
namespace {
struct Json {
    const ustr& s;
    size_t i = 0;
    int deep = 0;
    [[noreturn]] void bad() { fail(i >= s.size() ? "SyntaxError: Unexpected end of JSON input" : "SyntaxError: Unexpected token in JSON at position " + std::to_string(i)); }
    void gap() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    ustr text() {
        ustr o;
        for (++i;;) {
            const size_t a = i;
            while (i < s.size() && s[i] != '"' && s[i] != '\\' && s[i] >= 0x20) ++i;
            o.append(s, a, i - a);
            if (i >= s.size() || s[i] < 0x20) bad();
            if (s[i++] == '"') return o;
            const char16_t c = i < s.size() ? s[i++] : u'\0';
            switch (c) {
                case 'n': o += u'\n'; break;
                case 't': o += u'\t'; break;
                case 'r': o += u'\r'; break;
                case 'b': o += u'\b'; break;
                case 'f': o += u'\f'; break;
                case 'u': {
                    uint32_t u = 0;
                    for (int k = 0; k < 4; ++k, ++i) {
                        const char16_t h = i < s.size() ? s[i] : u'\0';
                        const int v = h >= '0' && h <= '9' ? h - '0' : (h | 32) >= 'a' && (h | 32) <= 'f' ? (h | 32) - 'a' + 10 : -1;
                        if (v < 0) bad();
                        u = u * 16 + uint32_t(v);
                    }
                    o += char16_t(u);
                    break;
                }
                case '"': case '\\': case '/': o += c; break;
                default: --i; bad();
            }
        }
    }
    Value value() {
        gap();
        if (i >= s.size() || ++deep > 200) bad();
        const char16_t c = s[i];
        Value v;
        if (c == '{') {
            Obj* o = object();
            ++i, gap();
            if (i < s.size() && s[i] == '}') ++i;
            else for (;;) {
                gap();
                if (i >= s.size() || s[i] != '"') bad();
                Str* k = atom(std::u16string_view(text()));
                gap();
                if (i >= s.size() || s[i] != ':') bad();
                ++i;
                o->put(k, value());
                gap();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; break; }
                bad();
            }
            v = Value(o);
        } else if (c == '[') {
            Arr* a = array();
            ++i, gap();
            if (i < s.size() && s[i] == ']') ++i;
            else for (;;) {
                a->a.push_back(value());
                gap();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; break; }
                bad();
            }
            v = Value(a);
        } else if (c == '"') v = Value(str(text()));
        else if (s.compare(i, 4, u"true") == 0) i += 4, v = Value::boolean(true);
        else if (s.compare(i, 5, u"false") == 0) i += 5, v = Value::boolean(false);
        else if (s.compare(i, 4, u"null") == 0) i += 4, v = Value::null();
        else {
            const size_t a = i;
            while (i < s.size() && s[i] < 128 && strchr("0123456789+-.eE", int(s[i])) && s[i]) ++i;
            char b[64];
            if (i == a || i - a >= sizeof b) bad();
            for (size_t k = a; k < i; ++k) b[k - a] = char(s[k]);
            double d = 0;
            const auto r = std::from_chars(b, b + (i - a), d);
            if (r.ec != std::errc() || r.ptr != b + (i - a)) bad();
            v = Value(d);
        }
        --deep;
        return v;
    }
};
}  // namespace
Value parseJson(const ustr& s) {
    Json j{s};
    const Value v = j.value();
    j.gap();
    if (j.i < s.size()) j.bad();
    return v;
}
ustr quote(const ustr& s) {
    ustr o = u"\"";
    for (size_t i = 0; i < s.size(); ++i) {
        const char16_t c = s[i];
        if (c == '"' || c == '\\') o += u'\\', o += c;
        else if (c == '\n') o += u"\\n";
        else if (c == '\r') o += u"\\r";
        else if (c == '\t') o += u"\\t";
        else if (c == '\b') o += u"\\b";
        else if (c == '\f') o += u"\\f";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", unsigned(c)); o += ustr(b, b + 6); }
        else o += c;
    }
    return o + u"\"";
}
static bool toJson(const Value& v, ustr* o, int deep) {  // false: nothing to write (undefined, a function)
    if (deep > 200) fail("Converting circular structure to JSON");
    switch (v.t) {
        case T::Undef: return false;
        case T::Num: if (std::isfinite(v.n)) *o += fromDigits(v.n); else *o += u"null"; return true;
        case T::Str: *o += quote(v.s->text()); return true;
        case T::Null: case T::Bool: *o += toStr(v); return true;
        default: break;
    }
    if (v.o->k == K::Func) return false;
    if (v.o->k == K::Array) {
        *o += u'[';
        bool first = true;
        for (const Value& x : static_cast<Arr*>(v.o)->a) { if (!first) *o += u','; first = false; if (!toJson(x, o, deep + 1)) *o += u"null"; }
        *o += u']';
        return true;
    }
    *o += u'{';
    bool first = true;
    for (Str* k : keysOf(v.o)) {
        ustr x;
        if (!toJson(v.o->own(k), &x, deep + 1)) continue;
        if (!first) *o += u',';
        first = false, *o += quote(k->text()) + u':' + x;
    }
    *o += u'}';
    return true;
}

// ---- what comes with the language ------------------------------------------------------------------------------------
static Value arg(Value* a, int n, int k) { return k < n ? a[k] : Value(); }
static Arr* arr(const Value& v) { if (!v.isObj() || v.o->k != K::Array) fail("not a list"); return static_cast<Arr*>(v.o); }
static size_t place(const Value& v, size_t size, double unset) {  // slice's numbers: from the end when below 0
    double d = v.undef() ? unset : toNum(v);
    if (d != d) d = 0;
    d = std::trunc(d);
    if (d < 0) d = std::max(0.0, d + double(size));
    return size_t(std::min(d, double(size)));
}
static std::string fixed(double d, int k) {
    if (std::fabs(d) >= 1e21) return utf8(fromDigits(d));
    char b[420];
    snprintf(b, sizeof b, "%.*f", k, d);
    const double by = std::pow(10.0, k), s = std::fabs(d) * by;
    if (s < 1e15 && s - std::floor(s) == 0.5 && s / by == std::fabs(d) && std::fabs(d) < 1e9) snprintf(b, sizeof b, "%s%.*f", d < 0 ? "-" : "", k, (std::floor(s) + 1) / by);  // a half goes up
    if (b[0] == '-' && strspn(b, "-0.") == strlen(b) && d == 0) return b + 1;
    return b;
}
static ustr grouped(double d) {  // toLocaleString('en-US')
    if (d != d) return u"NaN";
    if (std::isinf(d)) return d < 0 ? u"-\u221e" : u"\u221e";
    std::string s = fixed(std::fabs(d), 3);
    size_t dot = s.find('.');
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    dot = std::min(dot, s.size());
    for (int k = int(dot) - 3; k > 0; k -= 3) s.insert(size_t(k), ",");
    if (d < 0 || (d == 0 && std::signbit(d))) s = "-" + s;
    return ustr(s.begin(), s.end());
}
static int order(const Value& a, const Value& b) { return toS(a)->text().compare(toS(b)->text()); }
static void sortBy(std::vector<Value>* l, const Value& fn) {  // stable, and it bears a comparison that makes no sense
    const auto less = [&](const Value& x, const Value& y) {  // does y go before x?
        if (x.undef() || y.undef()) return x.undef() && !y.undef();
        if (fn.undef()) return order(y, x) < 0;
        Value a[2] = {x, y};
        return toNum(callFn(fn, Value(), a, 2)) > 0;
    };
    std::vector<Value> from = *l, to(l->size());
    const size_t n = from.size();
    for (size_t w = 1; w < n; w *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            const size_t mid = std::min(lo + w, n), hi = std::min(lo + 2 * w, n);
            size_t a = lo, b = mid;
            for (size_t k = lo; k < hi; ++k) to[k] = a < mid && (b >= hi || !less(from[a], from[b])) ? from[a++] : from[b++];
        }
        from.swap(to);
    }
    *l = from;
}
static void flatten(const Arr* a, int deep, Arr* out) {
    for (const Value& v : a->a) { if (deep > 0 && v.isObj() && v.o->k == K::Array) flatten(static_cast<Arr*>(v.o), deep - 1, out); else out->a.push_back(v); }
}
static Value mapGet(MapObj* m, const Value& k) { const auto it = m->at.find(Key{k}); return it == m->at.end() ? Value() : m->e[it->second].second; }
static void mapSet(MapObj* m, const Value& k, const Value& v) {
    const auto it = m->at.find(Key{k});
    if (it != m->at.end()) { m->e[it->second].second = v; return; }
    m->at[Key{k}] = m->e.size(), m->e.emplace_back(k, v), m->gone.push_back(false), ++m->count;
}
static bool mapDrop(MapObj* m, const Value& k) {
    const auto it = m->at.find(Key{k});
    if (it == m->at.end()) return false;
    m->gone[it->second] = true, m->e[it->second] = {}, m->at.erase(it), --m->count;
    return true;
}
static MapObj* mapOf(const Value& v) { if (!v.isObj() || (v.o->k != K::Map && v.o->k != K::Set)) fail("not a Map or Set"); return static_cast<MapObj*>(v.o); }
static Value list(std::vector<Value> l) { Arr* a = array(); a->a = std::move(l); return Value(a); }
static Value after(Prom* p, const Value& ok, const Value& bad) {
    React r;
    r.ok = ok, r.bad = bad, r.out = mk<Prom>();
    listen(p, r);
    return Value(r.out);
}
static ustr percent(const ustr& s, const char* keep) {
    ustr o;
    for (const char c : utf8(s)) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (isalnum(u) || (u < 128 && u && strchr(keep, c))) o += char16_t(u);
        else { char b[4]; snprintf(b, sizeof b, "%%%02X", u); o += ustr(b, b + 3); }
    }
    return o;
}
static ustr unpercent(const ustr& s) {
    std::string o;
    const std::string t = utf8(s);
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] != '%') { o += t[i]; continue; }
        if (i + 2 >= t.size() || !isxdigit(static_cast<unsigned char>(t[i + 1])) || !isxdigit(static_cast<unsigned char>(t[i + 2]))) fail("URIError: URI malformed");
        o += char(strtol(t.substr(i + 1, 2).c_str(), nullptr, 16)), i += 2;
    }
    return wide(o);
}

static void builtins(Vm& v) {
    Vm::In& I = *v.in;
    const auto on = [](std::unordered_map<Str*, Value>& m, const char* name, Native f) { m[atom(name)] = Value(native(std::move(f))); };
    using V = Value;
    // texts
    auto& S = I.strM;
    const auto TXT = [](const V& s) -> const ustr& { return toS(s)->text(); };
    on(S, "toString", [](V s, V*, int) { return V(toS(s)); });
    on(S, "includes", [TXT](V s, V* a, int n) { return V::boolean(TXT(s).find(toStr(arg(a, n, 0)), size_t(std::max(0.0, n > 1 ? toNum(a[1]) : 0))) != ustr::npos); });
    on(S, "indexOf", [TXT](V s, V* a, int n) { const size_t k = TXT(s).find(toStr(arg(a, n, 0)), size_t(std::max(0.0, n > 1 ? toNum(a[1]) : 0))); return V(k == ustr::npos ? -1.0 : double(k)); });
    on(S, "lastIndexOf", [TXT](V s, V* a, int n) { const size_t k = TXT(s).rfind(toStr(arg(a, n, 0))); return V(k == ustr::npos ? -1.0 : double(k)); });
    on(S, "startsWith", [TXT](V s, V* a, int n) { const ustr w = toStr(arg(a, n, 0)); return V::boolean(TXT(s).compare(std::min(TXT(s).size(), size_t(n > 1 ? toNum(a[1]) : 0)), w.size(), w) == 0); });
    on(S, "endsWith", [TXT](V s, V* a, int n) { const ustr w = toStr(arg(a, n, 0)); const ustr& t = TXT(s); return V::boolean(t.size() >= w.size() && t.compare(t.size() - w.size(), w.size(), w) == 0); });
    on(S, "slice", [TXT](V s, V* a, int n) { const ustr& t = TXT(s); const size_t x = place(arg(a, n, 0), t.size(), 0), y = place(arg(a, n, 1), t.size(), double(t.size())); return V(str(y > x ? t.substr(x, y - x) : ustr())); });
    on(S, "substring", [TXT](V s, V* a, int n) {
        const ustr& t = TXT(s);
        const auto at = [&](int k, double d) { const double x = k < n && !a[k].undef() ? toNum(a[k]) : d; return size_t(std::min(double(t.size()), std::max(0.0, x == x ? x : 0))); };
        const size_t x = at(0, 0), y = at(1, double(t.size()));
        return V(str(t.substr(std::min(x, y), std::max(x, y) - std::min(x, y))));
    });
    on(S, "charAt", [TXT](V s, V* a, int n) { const double k = n ? toNum(a[0]) : 0; return V(str(k >= 0 && k < double(TXT(s).size()) ? TXT(s).substr(size_t(k), 1) : ustr())); });
    on(S, "charCodeAt", [TXT](V s, V* a, int n) { const double k = n ? toNum(a[0]) : 0; return k >= 0 && k < double(TXT(s).size()) ? V(double(TXT(s)[size_t(k)])) : V(NAN); });
    on(S, "codePointAt", [TXT](V s, V* a, int n) {
        const ustr& t = TXT(s);
        const size_t k = size_t(n ? toNum(a[0]) : 0);
        if (k >= t.size()) return V();
        return t[k] >= 0xD800 && t[k] < 0xDC00 && k + 1 < t.size() ? V(double(0x10000 + ((t[k] - 0xD800) << 10) + (t[k + 1] - 0xDC00))) : V(double(t[k]));
    });
    on(S, "at", [TXT](V s, V* a, int n) { const ustr& t = TXT(s); double k = n ? toNum(a[0]) : 0; if (k < 0) k += double(t.size()); return k >= 0 && k < double(t.size()) ? V(str(t.substr(size_t(k), 1))) : V(); });
    on(S, "concat", [TXT](V s, V* a, int n) { ustr o = TXT(s); for (int k = 0; k < n; ++k) o += toStr(a[k]); return V(str(o)); });
    on(S, "repeat", [TXT](V s, V* a, int n) { ustr o; for (double k = toNum(arg(a, n, 0)); k >= 1 && o.size() < (1 << 24); --k) o += TXT(s); return V(str(o)); });
    const auto trim = [TXT](const V& s, bool x, bool y) { const ustr& t = TXT(s); size_t i = 0, j = t.size(); while (x && i < j && space(t[i])) ++i; while (y && j > i && space(t[j - 1])) --j; return V(str(t.substr(i, j - i))); };
    on(S, "trim", [trim](V s, V*, int) { return trim(s, true, true); });
    on(S, "trimStart", [trim](V s, V*, int) { return trim(s, true, false); });
    on(S, "trimEnd", [trim](V s, V*, int) { return trim(s, false, true); });
    const auto pad = [TXT](const V& s, V* a, int n, bool front) {
        ustr t = TXT(s), by = n > 1 ? toStr(a[1]) : ustr(u" "), fill;
        const double want = toNum(arg(a, n, 0));
        while (!by.empty() && double(t.size() + fill.size()) < want) fill += by[fill.size() % by.size()];
        return V(str(front ? fill + t : t + fill));
    };
    on(S, "padStart", [pad](V s, V* a, int n) { return pad(s, a, n, true); });
    on(S, "padEnd", [pad](V s, V* a, int n) { return pad(s, a, n, false); });
    const auto cased = [TXT](const V& s, bool up) {
        ustr o;
        for (char16_t c : TXT(s)) { if (up && c == 0xDF) o += u"SS"; else o += up ? re::upper(c) : re::lower(c); }
        return V(str(o));
    };
    for (const char* k : {"toLowerCase", "toLocaleLowerCase"}) on(S, k, [cased](V s, V*, int) { return cased(s, false); });
    for (const char* k : {"toUpperCase", "toLocaleUpperCase"}) on(S, k, [cased](V s, V*, int) { return cased(s, true); });
    on(S, "normalize", [TXT](V s, V* a, int n) {  // NFD for Western letters: enough for a search without accents
        if (!n || toStr(a[0]) != u"NFD") return V(toS(s));
        ustr o;
        for (char16_t c : TXT(s)) { char16_t m = 0; const char16_t b = re::base(c, &m); o += b; if (m) o += m; }
        return V(str(o));
    });
    on(S, "localeCompare", [TXT](V s, V* a, int n) { return V(re::collate(TXT(s), toStr(arg(a, n, 0)))); });
    on(S, "split", [TXT](V s, V* a, int n) {
        const ustr t = TXT(s);
        Arr* o = array();
        if (!n || a[0].undef()) { o->a.push_back(V(toS(s))); return V(o); }
        const double most = n > 1 && !a[1].undef() ? toNum(a[1]) : 4e9;
        if (a[0].isObj() && a[0].o->k == K::Regex) {
            Regex* r = static_cast<Regex*>(a[0].o);
            size_t from = 0, p = 0;
            std::vector<int> m;
            while (p < t.size() && re::search(r->prog, t, p, &m)) {
                if (m[0] >= int(t.size())) break;
                if (m[1] == m[0] && size_t(m[0]) == from) { ++p; continue; }
                o->a.push_back(V(str(t.substr(from, size_t(m[0]) - from))));
                for (size_t k = 2; k + 1 < m.size(); k += 2) o->a.push_back(m[k] < 0 ? V() : V(str(t.substr(size_t(m[k]), size_t(m[k + 1] - m[k])))));
                from = p = size_t(m[1]);
            }
            o->a.push_back(V(str(t.substr(from))));
        } else {
            const ustr by = toStr(a[0]);
            if (by.empty()) for (char16_t c : t) o->a.push_back(V(atom(std::u16string_view(&c, 1))));
            else for (size_t from = 0;;) {
                const size_t k = t.find(by, from);
                o->a.push_back(V(str(t.substr(from, k == ustr::npos ? k : k - from))));
                if (k == ustr::npos) break;
                from = k + by.size();
            }
        }
        if (double(o->a.size()) > most) o->a.resize(size_t(most));
        return V(o);
    });
    on(S, "replace", [](V s, V* a, int n) { return replace(s, arg(a, n, 0), arg(a, n, 1), false); });
    on(S, "replaceAll", [](V s, V* a, int n) { return replace(s, arg(a, n, 0), arg(a, n, 1), true); });
    on(S, "match", [TXT](V s, V* a, int n) {
        Regex* r = arg(a, n, 0).isObj() && a[0].o->k == K::Regex ? static_cast<Regex*>(a[0].o) : regex(toStr(arg(a, n, 0)), u"");
        if (r->flags.find(u'g') == ustr::npos) return execRe(r, s);
        Arr* o = array();
        const ustr& t = TXT(s);
        std::vector<int> m;
        for (size_t p = 0; p <= t.size() && re::search(r->prog, t, p, &m); p = size_t(m[1]) + (m[1] == m[0])) o->a.push_back(V(str(t.substr(size_t(m[0]), size_t(m[1] - m[0])))));
        return o->a.empty() ? V::null() : V(o);
    });
    on(S, "search", [TXT](V s, V* a, int n) { Regex* r = arg(a, n, 0).isObj() && a[0].o->k == K::Regex ? static_cast<Regex*>(a[0].o) : regex(toStr(arg(a, n, 0)), u""); std::vector<int> m; return V(re::search(r->prog, TXT(s), 0, &m) ? m[0] : -1); });
    // lists
    auto& A = I.arrM;
    const auto each = [](const V& s, V* a, int n, const std::function<bool(size_t, const V&, const V&)>& got) {  // got: false stops
        Arr* l = arr(s);
        const V fn = arg(a, n, 0);
        for (size_t i = 0; i < l->a.size(); ++i) {
            V b[3] = {l->a[i], V(double(i)), s};
            const V x = b[0], r = callFn(fn, arg(a, n, 1), b, 3);
            if (!got(i, x, r)) return;
        }
    };
    on(A, "forEach", [each](V s, V* a, int n) { each(s, a, n, [](size_t, const V&, const V&) { return true; }); return V(); });
    on(A, "map", [each](V s, V* a, int n) { Arr* o = array(); o->a.reserve(arr(s)->a.size()); each(s, a, n, [o](size_t, const V&, const V& r) { o->a.push_back(r); return true; }); return V(o); });
    on(A, "filter", [each](V s, V* a, int n) { Arr* o = array(); each(s, a, n, [o](size_t, const V& x, const V& r) { if (truthy(r)) o->a.push_back(x); return true; }); return V(o); });
    on(A, "find", [each](V s, V* a, int n) { V o; each(s, a, n, [&o](size_t, const V& x, const V& r) { if (truthy(r)) { o = x; return false; } return true; }); return o; });
    on(A, "findIndex", [each](V s, V* a, int n) { V o(-1); each(s, a, n, [&o](size_t i, const V&, const V& r) { if (truthy(r)) { o = V(double(i)); return false; } return true; }); return o; });
    on(A, "some", [each](V s, V* a, int n) { bool o = false; each(s, a, n, [&o](size_t, const V&, const V& r) { return !(o = truthy(r)); }); return V::boolean(o); });
    on(A, "every", [each](V s, V* a, int n) { bool o = true; each(s, a, n, [&o](size_t, const V&, const V& r) { return o = truthy(r); }); return V::boolean(o); });
    on(A, "flatMap", [each](V s, V* a, int n) { Arr* o = array(); each(s, a, n, [o](size_t, const V&, const V& r) { if (r.isObj() && r.o->k == K::Array) { for (const V& x : static_cast<Arr*>(r.o)->a) o->a.push_back(x); } else o->a.push_back(r); return true; }); return V(o); });
    on(A, "flat", [](V s, V* a, int n) { Arr* o = array(); flatten(arr(s), n && !a[0].undef() ? int(std::min(100.0, toNum(a[0]))) : 1, o); return V(o); });
    on(A, "reduce", [](V s, V* a, int n) {
        Arr* l = arr(s);
        size_t i = 0;
        if (n < 2 && l->a.empty()) fail("Reduce of empty array with no initial value");
        V sum = n > 1 ? a[1] : l->a[i++];
        const V fn = arg(a, n, 0);
        for (; i < l->a.size(); ++i) { V b[4] = {sum, l->a[i], V(double(i)), s}; sum = callFn(fn, V(), b, 4); }
        return sum;
    });
    on(A, "join", [](V s, V* a, int n) { return V(str(joined(arr(s), n && !a[0].undef() ? toStr(a[0]) : ustr(u",")))); });
    on(A, "toString", [](V s, V*, int) { return V(str(joined(arr(s), u","))); });
    on(A, "includes", [](V s, V* a, int n) { const Key k{arg(a, n, 0)}; for (const V& x : arr(s)->a) if (Key{x} == k) return V::boolean(true); return V::boolean(false); });
    on(A, "indexOf", [](V s, V* a, int n) { const Arr* l = arr(s); for (size_t i = 0; i < l->a.size(); ++i) if (same(l->a[i], arg(a, n, 0))) return V(double(i)); return V(-1); });
    on(A, "lastIndexOf", [](V s, V* a, int n) { const Arr* l = arr(s); for (size_t i = l->a.size(); i--;) if (same(l->a[i], arg(a, n, 0))) return V(double(i)); return V(-1); });
    on(A, "push", [](V s, V* a, int n) { Arr* l = arr(s); for (int k = 0; k < n; ++k) l->a.push_back(a[k]); return V(double(l->a.size())); });
    on(A, "pop", [](V s, V*, int) { Arr* l = arr(s); if (l->a.empty()) return V(); const V x = l->a.back(); l->a.pop_back(); return x; });
    on(A, "shift", [](V s, V*, int) { Arr* l = arr(s); if (l->a.empty()) return V(); const V x = l->a.front(); l->a.erase(l->a.begin()); return x; });
    on(A, "unshift", [](V s, V* a, int n) { Arr* l = arr(s); l->a.insert(l->a.begin(), a, a + n); return V(double(l->a.size())); });
    on(A, "slice", [](V s, V* a, int n) { const Arr* l = arr(s); const size_t x = place(arg(a, n, 0), l->a.size(), 0), y = place(arg(a, n, 1), l->a.size(), double(l->a.size())); return list(y > x ? std::vector<V>(l->a.begin() + ptrdiff_t(x), l->a.begin() + ptrdiff_t(y)) : std::vector<V>()); });
    on(A, "splice", [](V s, V* a, int n) {
        Arr* l = arr(s);
        const size_t x = place(arg(a, n, 0), l->a.size(), 0), k = n < 2 ? l->a.size() - x : size_t(std::min(double(l->a.size() - x), std::max(0.0, toNum(a[1]))));
        std::vector<V> out(l->a.begin() + ptrdiff_t(x), l->a.begin() + ptrdiff_t(x + k));
        l->a.erase(l->a.begin() + ptrdiff_t(x), l->a.begin() + ptrdiff_t(x + k));
        if (n > 2) l->a.insert(l->a.begin() + ptrdiff_t(x), a + 2, a + n);
        return list(out);
    });
    on(A, "concat", [](V s, V* a, int n) { std::vector<V> o = arr(s)->a; for (int k = 0; k < n; ++k) { if (a[k].isObj() && a[k].o->k == K::Array) { const auto& m = static_cast<Arr*>(a[k].o)->a; o.insert(o.end(), m.begin(), m.end()); } else o.push_back(a[k]); } return list(o); });
    on(A, "reverse", [](V s, V*, int) { std::reverse(arr(s)->a.begin(), arr(s)->a.end()); return s; });
    on(A, "sort", [](V s, V* a, int n) { std::vector<V> l = arr(s)->a; sortBy(&l, arg(a, n, 0)); arr(s)->a = l; return s; });
    on(A, "fill", [](V s, V* a, int n) { for (V& x : arr(s)->a) x = arg(a, n, 0); return s; });
    on(A, "at", [](V s, V* a, int n) { const Arr* l = arr(s); double k = n ? toNum(a[0]) : 0; if (k < 0) k += double(l->a.size()); return k >= 0 && k < double(l->a.size()) ? l->a[size_t(k)] : V(); });
    on(A, "keys", [](V s, V*, int) { std::vector<V> o; for (size_t i = 0; i < arr(s)->a.size(); ++i) o.push_back(V(double(i))); return list(o); });
    on(A, "values", [](V s, V*, int) { return list(arr(s)->a); });
    on(A, "entries", [](V s, V*, int) { std::vector<V> o; const Arr* l = arr(s); for (size_t i = 0; i < l->a.size(); ++i) o.push_back(list({V(double(i)), l->a[i]})); return list(o); });
    // numbers
    on(I.numM, "toFixed", [](V s, V* a, int n) { const double d = toNum(s); return V(str(d == d && std::isfinite(d) ? fixed(d, n ? int(toNum(a[0])) : 0).c_str() : toStr(s) == u"NaN" ? "NaN" : d < 0 ? "-Infinity" : "Infinity")); });
    on(I.numM, "toString", [](V s, V* a, int n) {
        const int base = n && !a[0].undef() ? int(toNum(a[0])) : 10;
        if (base == 10) return V(str(toStr(s)));
        std::string o;
        for (uint64_t x = uint64_t(std::fabs(s.n)); x || o.empty(); x /= uint64_t(base)) o.insert(o.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[x % uint64_t(base)]);
        return V(str(((s.n < 0 ? "-" : "") + o).c_str()));
    });
    on(I.numM, "toLocaleString", [](V s, V*, int) { return V(str(grouped(s.n))); });
    // functions
    on(I.fnM, "call", [](V s, V* a, int n) { return callFn(s, arg(a, n, 0), a + (n > 0), n > 0 ? n - 1 : 0); });
    on(I.fnM, "apply", [](V s, V* a, int n) { std::vector<V> l = n > 1 && !a[1].nil() ? listOf(a[1]) : std::vector<V>(); return callFn(s, arg(a, n, 0), l.data(), int(l.size())); });
    on(I.fnM, "bind", [](V s, V* a, int n) {
        Arr* hold = array();
        hold->a.assign(a, a + n);
        Func* f = native([s, hold](V, V* b, int m) { std::vector<V> l(hold->a.begin() + (hold->a.empty() ? 0 : 1), hold->a.end()); l.insert(l.end(), b, b + m); return callFn(s, hold->a.empty() ? V() : hold->a[0], l.data(), int(l.size())); });
        f->put(atom("bound"), V(hold)), f->self = s;  // (seen by the collector)
        return V(f);
    });
    // Map and Set
    for (auto* m : {&I.mapM, &I.setM}) {
        on(*m, "has", [](V s, V* a, int n) { return V::boolean(mapOf(s)->at.count(Key{arg(a, n, 0)}) != 0); });
        on(*m, "delete", [](V s, V* a, int n) { return V::boolean(mapDrop(mapOf(s), arg(a, n, 0))); });
        on(*m, "clear", [](V s, V*, int) { MapObj* x = mapOf(s); x->e.clear(), x->gone.clear(), x->at.clear(), x->count = 0; return V(); });
        on(*m, "forEach", [](V s, V* a, int n) { MapObj* x = mapOf(s); for (size_t i = 0; i < x->e.size(); ++i) if (!x->gone[i]) { V b[3] = {s.o->k == K::Map ? x->e[i].second : x->e[i].first, x->e[i].first, s}; callFn(arg(a, n, 0), V(), b, 3); } return V(); });
        on(*m, "keys", [](V s, V*, int) { std::vector<V> o; MapObj* x = mapOf(s); for (size_t i = 0; i < x->e.size(); ++i) if (!x->gone[i]) o.push_back(x->e[i].first); return list(o); });
        on(*m, "values", [](V s, V*, int) { std::vector<V> o; MapObj* x = mapOf(s); for (size_t i = 0; i < x->e.size(); ++i) if (!x->gone[i]) o.push_back(s.o->k == K::Map ? x->e[i].second : x->e[i].first); return list(o); });
        on(*m, "entries", [](V s, V*, int) { std::vector<V> o; MapObj* x = mapOf(s); for (size_t i = 0; i < x->e.size(); ++i) if (!x->gone[i]) o.push_back(list({x->e[i].first, s.o->k == K::Map ? x->e[i].second : x->e[i].first})); return list(o); });
    }
    on(I.mapM, "get", [](V s, V* a, int n) { return mapGet(mapOf(s), arg(a, n, 0)); });
    on(I.mapM, "set", [](V s, V* a, int n) { mapSet(mapOf(s), arg(a, n, 0), arg(a, n, 1)); return s; });
    on(I.setM, "add", [](V s, V* a, int n) { mapSet(mapOf(s), arg(a, n, 0), V()); return s; });
    // regular expressions, promises
    on(I.reM, "test", [](V s, V* a, int n) { return V::boolean(execRe(static_cast<Regex*>(s.o), arg(a, n, 0)).isObj()); });
    on(I.reM, "exec", [](V s, V* a, int n) { return execRe(static_cast<Regex*>(s.o), arg(a, n, 0)); });
    on(I.promM, "then", [](V s, V* a, int n) { return after(static_cast<Prom*>(s.o), arg(a, n, 0), arg(a, n, 1)); });
    on(I.promM, "catch", [](V s, V* a, int n) { return after(static_cast<Prom*>(s.o), V(), arg(a, n, 0)); });
    on(I.promM, "finally", [](V s, V* a, int n) {
        const V fn = arg(a, n, 0);
        Func* ok = native([fn](V, V* b, int m) { callFn(fn, V(), nullptr, 0); return arg(b, m, 0); });
        Func* bad = native([fn](V, V* b, int m) -> V { callFn(fn, V(), nullptr, 0); throw Throw{arg(b, m, 0)}; });
        ok->self = bad->self = fn;
        return after(static_cast<Prom*>(s.o), V(ok), V(bad));
    });
    // the globals
    const auto space_ = [&](const char* name, std::initializer_list<std::pair<const char*, Native>> l) { Obj* o = object(); for (const auto& x : l) o->put(atom(x.first), V(native(x.second))); v.def(name, V(o)); return o; };
    const auto maths = [](double (*f)(double)) { return Native([f](V, V* a, int n) { return V(f(toNum(arg(a, n, 0)))); }); };
    Obj* M = space_("Math", {{"floor", maths([](double d) { return std::floor(d); })}, {"ceil", maths([](double d) { return std::ceil(d); })}, {"abs", maths([](double d) { return std::fabs(d); })},
        {"trunc", maths([](double d) { return std::trunc(d); })}, {"sqrt", maths([](double d) { return std::sqrt(d); })}, {"round", maths([](double d) { const double f = std::floor(d); return d - f >= 0.5 ? f + 1 : f; })},
        {"sign", maths([](double d) { return d > 0 ? 1.0 : d < 0 ? -1.0 : d; })}, {"log10", maths([](double d) { return std::log10(d); })},
        {"pow", [](V, V* a, int n) { return V(std::pow(toNum(arg(a, n, 0)), toNum(arg(a, n, 1)))); }},
        {"random", [](V, V*, int) { static uint64_t x = uint64_t(clockMs()) | 1; x ^= x << 13, x ^= x >> 7, x ^= x << 17; return V(double(x >> 11) / 9007199254740992.0); }},
        {"max", [](V, V* a, int n) { double m = -INFINITY; for (int k = 0; k < n; ++k) { const double d = toNum(a[k]); if (d != d) return V(NAN); m = std::max(m, d); } return V(m); }},
        {"min", [](V, V* a, int n) { double m = INFINITY; for (int k = 0; k < n; ++k) { const double d = toNum(a[k]); if (d != d) return V(NAN); m = std::min(m, d); } return V(m); }}});
    M->put(atom("PI"), V(3.141592653589793));
    space_("JSON", {{"parse", [](V, V* a, int n) { return parseJson(toStr(arg(a, n, 0))); }}, {"stringify", [](V, V* a, int n) { ustr o; return toJson(arg(a, n, 0), &o, 0) ? V(str(o)) : V(); }}});
    const auto cls = [&](const char* name, Native make, std::initializer_list<std::pair<const char*, Native>> l) { Func* f = native(std::move(make)); for (const auto& x : l) f->put(atom(x.first), V(native(x.second))); v.def(name, V(f)); return f; };
    cls("Object", [](V, V* a, int n) { return n && a[0].isObj() ? a[0] : V(object()); },
        {{"keys", [](V, V* a, int n) { std::vector<V> o; const V x = arg(a, n, 0); if (x.nil()) fail("Cannot convert undefined or null to object"); if (x.isObj()) { if (x.o->k == K::Array) for (size_t i = 0; i < arr(x)->a.size(); ++i) o.push_back(V(str(fromDigits(double(i))))); for (Str* k : keysOf(x.o)) o.push_back(V(k)); } return list(o); }},
         {"values", [](V, V* a, int n) { std::vector<V> o; const V x = arg(a, n, 0); if (x.nil()) fail("Cannot convert undefined or null to object"); if (x.isObj()) { if (x.o->k == K::Array) o = arr(x)->a; for (Str* k : keysOf(x.o)) o.push_back(x.o->own(k)); } return list(o); }},
         {"entries", [](V, V* a, int n) { std::vector<V> o; const V x = arg(a, n, 0); if (x.nil()) fail("Cannot convert undefined or null to object"); if (x.isObj()) { if (x.o->k == K::Array) for (size_t i = 0; i < arr(x)->a.size(); ++i) o.push_back(list({V(str(fromDigits(double(i)))), arr(x)->a[i]})); for (Str* k : keysOf(x.o)) o.push_back(list({V(k), x.o->own(k)})); } return list(o); }},
         {"assign", [](V, V* a, int n) { const V to = arg(a, n, 0); for (int k = 1; k < n; ++k) if (a[k].isObj() && to.isObj()) for (Str* s : keysOf(a[k].o)) to.o->put(s, a[k].o->own(s)); return to; }},
         {"fromEntries", [](V, V* a, int n) { Obj* o = object(); for (const V& x : listOf(arg(a, n, 0))) setBy(V(o), getBy(x, V(0)), getBy(x, V(1))); return V(o); }},
         {"freeze", [](V, V* a, int n) { return arg(a, n, 0); }}});
    cls("Array", [](V, V* a, int n) { Arr* l = array(); if (n == 1 && a[0].t == T::Num) setLength(l, a[0].n); else l->a.assign(a, a + n); return V(l); },
        {{"isArray", [](V, V* a, int n) { return V::boolean(n && a[0].isObj() && a[0].o->k == K::Array); }},
         {"of", [](V, V* a, int n) { return list(std::vector<V>(a, a + n)); }},
         {"from", [](V, V* a, int n) {
              std::vector<V> l;
              const V x = arg(a, n, 0);
              if (x.isObj() && x.o->k == K::Plain) { const double c = toNum(get(x, in().length)); for (double i = 0; i < c; ++i) l.push_back(getBy(x, V(i))); } else l = listOf(x);
              if (n > 1) for (size_t i = 0; i < l.size(); ++i) { V b[2] = {l[i], V(double(i))}; l[i] = callFn(a[1], V(), b, 2); }
              return list(l);
          }}});
    cls("String", [](V, V* a, int n) { return n ? V(toS(a[0])) : V(str("")); },
        {{"fromCharCode", [](V, V* a, int n) { ustr o; for (int k = 0; k < n; ++k) o += char16_t(toInt(a[k])); return V(str(o)); }}});
    const Native isNum = [](V, V* a, int n) { return V::boolean(n && a[0].t == T::Num && std::isfinite(a[0].n)); };
    const Native pInt = [](V, V* a, int n) {
        std::string s = utf8(toStr(arg(a, n, 0)));
        int base = n > 1 ? toInt(a[1]) : 10;
        size_t i = s.find_first_not_of(" \t\r\n");
        if (i == std::string::npos) return V(NAN);
        double sign = 1, r = 0;
        if (s[i] == '-' || s[i] == '+') sign = s[i++] == '-' ? -1 : 1;
        if (s.compare(i, 2, "0x") == 0 && (n < 2 || base == 16)) i += 2, base = 16;
        bool any = false;
        for (; i < s.size(); ++i, any = true) { const int c = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : isalpha(static_cast<unsigned char>(s[i])) ? (s[i] | 32) - 'a' + 10 : 99; if (c >= base) break; r = r * base + c; }
        return V(any ? sign * r : NAN);
    };
    const Native pFloat = [](V, V* a, int n) { const std::string s = utf8(toStr(arg(a, n, 0))); const size_t i = s.find_first_not_of(" \t\r\n"); double d = NAN; if (i != std::string::npos) { const char* from = s.data() + i + (s[i] == '+'); if (std::from_chars(from, s.data() + s.size(), d).ec != std::errc()) d = NAN; } return V(d); };
    cls("Number", [](V, V* a, int n) { return V(n ? toNum(a[0]) : 0.0); }, {{"isFinite", isNum}, {"parseInt", pInt}, {"parseFloat", pFloat},
        {"isInteger", [](V, V* a, int n) { return V::boolean(n && a[0].t == T::Num && std::isfinite(a[0].n) && a[0].n == std::floor(a[0].n)); }},
        {"isNaN", [](V, V* a, int n) { return V::boolean(n && a[0].t == T::Num && a[0].n != a[0].n); }}})->put(atom("MAX_SAFE_INTEGER"), V(9007199254740991.0));
    v.def("Boolean", [](V, V* a, int n) { return V::boolean(n && truthy(a[0])); });
    v.def("parseInt", pInt), v.def("parseFloat", pFloat);
    v.def("isNaN", [](V, V* a, int n) { const double d = toNum(arg(a, n, 0)); return V::boolean(d != d); });
    v.def("isFinite", [](V, V* a, int n) { return V::boolean(std::isfinite(toNum(arg(a, n, 0)))); });
    v.def("NaN", V(NAN)), v.def("Infinity", V(INFINITY));
    cls("Date", [](V, V*, int) { Obj* o = object(); const double t = clockMs(); o->put(atom("getTime"), V(native([t](V, V*, int) { return V(t); }))); return V(o); }, {{"now", [](V, V*, int) { return V(clockMs()); }}});
    for (const char* kind : {"Error", "TypeError", "RangeError", "SyntaxError"})
        v.def(kind, [kind](V, V* a, int n) { Obj* o = object(); o->k = K::Error; o->put(in().name, V(str(kind))), o->put(in().message, n && !a[0].undef() ? V(toS(a[0])) : V(str(""))); return V(o); });
    const auto maker = [](K k) { return Native([k](V, V* a, int n) { MapObj* m = mk<MapObj>(); m->k = k; if (n && !a[0].nil()) for (const V& x : listOf(a[0])) { if (k == K::Set) mapSet(m, x, V()); else mapSet(m, getBy(x, V(0)), getBy(x, V(1))); } return V(m); }); };
    v.def("Map", maker(K::Map)), v.def("WeakMap", maker(K::Map)), v.def("Set", maker(K::Set)), v.def("WeakSet", maker(K::Set));
    v.def("RegExp", [](V, V* a, int n) { const V x = arg(a, n, 0); return V(x.isObj() && x.o->k == K::Regex ? regex(static_cast<Regex*>(x.o)->src, n > 1 ? toStr(a[1]) : static_cast<Regex*>(x.o)->flags) : regex(toStr(x), n > 1 && !a[1].undef() ? toStr(a[1]) : ustr())); });
    cls("Promise", [](V, V* a, int n) {
            Prom* p = mk<Prom>();
            Func *ok = native([p](V, V* b, int m) { resolve(p, arg(b, m, 0)); return V(); }), *bad = native([p](V, V* b, int m) { settle(p, 2, arg(b, m, 0)); return V(); });
            ok->self = bad->self = V(p);
            V b[2] = {V(ok), V(bad)};
            try { callFn(arg(a, n, 0), V(), b, 2); } catch (const Throw& t) { settle(p, 2, t.v); }
            return V(p);
        }, {{"resolve", [](V, V* a, int n) { return V(promised(arg(a, n, 0))); }},
            {"reject", [](V, V* a, int n) { Prom* p = mk<Prom>(); settle(p, 2, arg(a, n, 0)); return V(p); }},
            {"all", [](V, V* a, int n) {
                 Prom* out = mk<Prom>();
                 Arr* got = array();
                 const std::vector<V> l = listOf(arg(a, n, 0));
                 got->a.resize(l.size());
                 auto left = std::make_shared<size_t>(l.size());
                 if (l.empty()) settle(out, 1, V(got));
                 for (size_t i = 0; i < l.size(); ++i) {
                     Func* ok = native([out, got, left, i](V, V* b, int m) { got->a[i] = arg(b, m, 0); if (!--*left) settle(out, 1, V(got)); return V(); });
                     Func* bad = native([out](V, V* b, int m) { settle(out, 2, arg(b, m, 0)); return V(); });
                     ok->self = V(out), ok->put(atom("got"), V(got)), bad->self = V(out);
                     after(promised(l[i]), V(ok), V(bad));
                 }
                 return V(out);
             }}});
    v.def("encodeURIComponent", [](V, V* a, int n) { return V(str(percent(toStr(arg(a, n, 0)), "-_.!~*'()"))); });
    v.def("encodeURI", [](V, V* a, int n) { return V(str(percent(toStr(arg(a, n, 0)), "-_.!~*'();/?:@&=+$,#"))); });
    v.def("decodeURIComponent", [](V, V* a, int n) { return V(str(unpercent(toStr(arg(a, n, 0))))); });
    const auto timer = [](bool again) {
        return Native([again](V, V* a, int n) {
            const double ms = std::max(again ? 10.0 : 0.0, n > 1 ? toNum(a[1]) : 0.0);
            Timer t{in().nextTimer++, double(GetTickCount64()) + (ms == ms ? ms : 0), again ? ms : 0, arg(a, n, 0), {}};
            for (int k = 2; k < n; ++k) t.args.push_back(a[k]);
            in().timers.push_back(t);
            return V(t.id);
        });
    };
    v.def("setTimeout", timer(false)), v.def("setInterval", timer(true));
    const Native stop = [](V, V* a, int n) { const double id = toNum(arg(a, n, 0)); auto& l = in().timers; for (size_t i = 0; i < l.size(); ++i) if (l[i].id == id) { l.erase(l.begin() + ptrdiff_t(i)); break; } return V(); };
    v.def("clearTimeout", stop), v.def("clearInterval", stop);
}

// ---- running ---------------------------------------------------------------------------------------------------------
Vm::Vm() : in(new In) {
    vm = this;
    In& I = *in;
    I.length = atom("length"), I.size = atom("size"), I.message = atom("message"), I.name = atom("name"), I.lastIndex = atom("lastIndex"), I.index = atom("index"), I.toStringS = atom("toString");
    I.global.global = I.global.fn = true;
    I.env = mk<Env>();
    I.home = IsThreadAFiber() ? GetCurrentFiber() : (I.converted = true, ConvertThreadToFiber(nullptr));
    builtins(*this);
}
Vm::~Vm() {
    for (auto& f : in->fibers) if (f->h) DeleteFiber(f->h);  // (one that still waits: its stack goes with it)
    if (in->converted) ConvertFiberToThread();
    in->micro.clear(), in->timers.clear();
    for (Cell* c = in->heap; c;) { Cell* n = c->next; delete c; c = n; }
    in->heap = nullptr;
    delete in;
    if (vm == this) vm = nullptr;
}
void Vm::def(const char* name, Value v) {
    const int k = in->global.add(atom(name));
    if (in->env->v.size() <= size_t(k)) in->env->v.resize(size_t(k) + 1);
    in->env->v[size_t(k)] = v;
}
void Vm::run(const ustr& code, const char* file) {
    Lexer lx(code, file);
    Parser p;
    p.own = lx.all(false), p.t = &p.own, p.sc = &in->global, p.file = file;
    std::vector<N> l;
    std::vector<FnDecl*> h;
    p.statements(&l, &h);
    if (p.cur().t != Tk::End) p.bad("a } too many");
    if (in->env->v.size() < in->global.names.size()) in->env->v.resize(in->global.names.size());
    Frame f{in->env, Value(), Value()};
    hoist(h, f);
    runAll(l, f);
}
Value Vm::handler(const ustr& code, Value self) {
    Lexer lx(code, "a button");
    Parser p;
    p.own = lx.all(false), p.t = &p.own, p.sc = &in->global, p.file = "a button";
    FnNode* n = p.nd<FnNode>();
    n->scope = p.open(true);
    p.statements(&n->body, &n->hoisted);
    if (p.cur().t != Tk::End) p.bad("a } too many");
    return runBody(n, in->env, self, nullptr, 0);
}
bool Vm::idle() {
    if (!in->micro.empty()) {
        const Micro m = in->micro.front();
        in->micro.pop_front();
        if (m.r.f) { m.r.f->val = m.v, m.r.f->threw = m.state == 2; resume(m.r.f); return true; }
        const Value& fn = m.state == 1 ? m.r.ok : m.r.bad;
        if (!fn.isObj() || fn.o->k != K::Func) {  // nobody listens here: on to the next one
            if (m.r.out) { if (m.state == 1) resolve(m.r.out, m.v); else settle(m.r.out, 2, m.v); }
            return true;
        }
        try {
            Value a[1] = {m.v};
            const Value v = callFn(fn, Value(), a, 1);
            if (m.r.out) resolve(m.r.out, v);
        } catch (const Throw& t) {
            if (m.r.out) { if (!m.r.out->heard && m.r.out->then.empty()) log("error: " + say(t.v)); settle(m.r.out, 2, t.v); }
        }
        return true;
    }
    const double now = double(GetTickCount64());
    size_t at = in->timers.size();
    for (size_t i = 0; i < in->timers.size(); ++i) if (in->timers[i].due <= now && (at == in->timers.size() || in->timers[i].due < in->timers[at].due)) at = i;
    if (at == in->timers.size()) return false;
    Timer t = in->timers[at];
    if (t.every > 0) in->timers[at].due = now + t.every;
    else in->timers.erase(in->timers.begin() + ptrdiff_t(at));
    try { callFn(t.fn, Value(), t.args.data(), int(t.args.size())); } catch (const Throw& e) { log("error: " + say(e.v)); }
    return true;
}
double Vm::wait() const {
    if (!in->micro.empty()) return 0;
    double w = -1;
    const double now = double(GetTickCount64());
    for (const Timer& t : in->timers) { const double d = std::max(0.0, t.due - now); if (w < 0 || d < w) w = d; }
    return w;
}
void Vm::unkeep(Value* v) { kept.erase(std::remove(kept.begin(), kept.end(), v), kept.end()); }
void Vm::tidy() {
    In& I = *in;
    bool waiting = false;
    for (const auto& f : I.fibers) waiting = waiting || f->waits;
    if (I.made < (waiting ? 900000u : 300000u) || I.cur) return;  // (best when nothing waits: then nothing of ours is on any stack)
    I.made = 0;
    reach(I.env);
    for (const auto& a : I.atoms) reach(a.second);
    for (auto* m : {&I.strM, &I.arrM, &I.numM, &I.fnM, &I.mapM, &I.setM, &I.reM, &I.promM}) for (const auto& x : *m) reach(x.second);
    for (const Micro& m : I.micro) { reach(m.v), reach(m.r.ok), reach(m.r.bad), reach(m.r.out); }
    for (const Timer& t : I.timers) { reach(t.fn); for (const Value& a : t.args) reach(a); }
    for (const Value* v : kept) reach(*v);
    if (waiting) {  // whatever looks like one of our things on a stack that waits is kept
        std::vector<std::pair<uintptr_t, Cell*>> all;
        all.reserve(cells);
        for (Cell* c = I.heap; c; c = c->next) all.emplace_back(reinterpret_cast<uintptr_t>(c), c);
        std::sort(all.begin(), all.end());
        const auto look = [&](uintptr_t w) {
            auto it = std::upper_bound(all.begin(), all.end(), std::make_pair(w, reinterpret_cast<Cell*>(~uintptr_t(0))));
            if (it == all.begin()) return;
            --it;
            if (w - it->first < 256) reach(it->second);  // (also a pointer to somewhere inside it)
        };
        for (const auto& f : I.fibers) {
            if (!f->waits) continue;
            reach(f->val), reach(f->out);
            for (char* p = f->low; p + 8 <= f->base; p += 8) { uintptr_t w; memcpy(&w, p, 8); look(w); }
        }
    }
    while (!I.marks.empty()) { Cell* c = I.marks.back(); I.marks.pop_back(); c->trace(); }
    for (Cell** c = &I.heap; *c;) {
        if ((*c)->mark) { (*c)->mark = false, c = &(*c)->next; continue; }
        Cell* gone = *c;
        *c = gone->next, --cells;
        delete gone;
    }
}
}  // namespace js
