// The simple phone: a page's world around js.cpp. A few elements, an address, a history, the files the pages read: what app.js needs of a browser.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "glass.h"
#include "pages.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>

#include "js.h"
#include "jsre.h"
#include "paint.h"

namespace pages {
namespace {
using js::Value;
using js::ustr;
using js::K;
using js::T;

std::wstring g_dir;  // <ViceLiving>\phone
std::function<void(const std::string&)> g_log = [](const std::string&) {};
std::mutex g_lock;
std::deque<std::string> g_in, g_out;
HANDLE g_wake = nullptr, g_thread = nullptr;
std::atomic<bool> g_quit{false};
double g_fixedClock = 0;  // (tools: every run the same)

std::wstring w16(const ustr& s) { return std::wstring(s.begin(), s.end()); }
ustr u16(const char* s) { return js::wide(s); }

// ---- files -----------------------------------------------------------------------------------------------------------
bool readFile(const std::wstring& path, std::string* out, size_t most = 8u << 20) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart >= 0 && uint64_t(size.QuadPart) <= most;
    if (ok) {
        out->resize(size_t(size.QuadPart));
        size_t at = 0;
        DWORD got = 0;
        while (at < out->size() && ReadFile(f, &(*out)[at], DWORD(std::min<size_t>(out->size() - at, 1 << 20)), &got, nullptr) && got) at += got;
        out->resize(at);
    }
    CloseHandle(f);
    return ok;
}
bool writeFile(const std::wstring& path, const std::string& text, bool append) {
    HANDLE f = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, append ? OPEN_ALWAYS : CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    const bool ok = WriteFile(f, text.data(), DWORD(text.size()), &done, nullptr) && done == text.size();
    CloseHandle(f);
    return ok;
}
bool isFile(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
std::string noBom(std::string s) { return s.compare(0, 3, "\xEF\xBB\xBF") == 0 ? s.substr(3) : s; }
const struct { const char *name, *file; bool append; } kFiles[] = {{"catalog", "catalog.json", false}, {"results", "results.json", false}, {"furniture", "furniture.json", false}, {"clothes", "clothes.json", false},
    {"pets", "pets.json", false}, {"modshop", "modshop.json", false}, {"cards", "cards.json", false}, {"requests", "requests.txt", true}};

// ---- the page's elements ---------------------------------------------------------------------------------------------
struct Elem;
struct World;
World* W = nullptr;
struct Elem : js::Obj {
    std::string tag;  // "" : a text
    ustr text;
    std::vector<std::pair<std::string, ustr>> attrs;
    std::vector<Elem*> kids;
    Elem* up = nullptr;
    js::Obj *data = nullptr, *cls = nullptr;
    Elem() { k = K::Host; }
    const ustr* attr(const char* n) const { for (const auto& a : attrs) if (a.first == n) return &a.second; return nullptr; }
    void setAttr(const std::string& n, const ustr& v) { for (auto& a : attrs) if (a.first == n) { a.second = v; return; } attrs.emplace_back(n, v); }
    bool is(const char* c) const {  // has this class
        const ustr* a = attr("class");
        if (!a) return false;
        const ustr w = u16(c);
        for (size_t i = a->find(w); i != ustr::npos; i = a->find(w, i + 1)) if ((i == 0 || (*a)[i - 1] == ' ') && (i + w.size() == a->size() || (*a)[i + w.size()] == ' ')) return true;
        return false;
    }
    void trace() override { Obj::trace(), js::reach(up), js::reach(data), js::reach(cls); for (Elem* e : kids) js::reach(e); }
    size_t bytes() const override { return sizeof(Elem); }
    bool hostGet(js::Str* key, Value* out) override;
    bool hostSet(js::Str* key, const Value& v) override;
};
Elem* elem(const std::string& tag) { Elem* e = new Elem; e->tag = tag; js::adopt(e); return e; }

ustr entities(const ustr& s) {
    if (s.find(u'&') == ustr::npos) return s;
    ustr o;
    for (size_t i = 0; i < s.size(); ++i) {
        const size_t e = s[i] == '&' ? s.find(u';', i) : ustr::npos;
        if (e == ustr::npos || e - i > 9) { o += s[i]; continue; }
        const std::string n = js::utf8(std::u16string_view(s).substr(i + 1, e - i - 1));
        char32_t c = n == "amp" ? '&' : n == "lt" ? '<' : n == "gt" ? '>' : n == "quot" ? '"' : n == "apos" ? '\'' : n == "nbsp" ? 0xA0 : 0;
        if (n.size() > 1 && n[0] == '#') c = char32_t(n[1] == 'x' ? strtoul(n.c_str() + 2, nullptr, 16) : strtoul(n.c_str() + 1, nullptr, 10));
        if (!c || c > 0xFFFF) { o += s[i]; continue; }
        o += char16_t(c), i = e;
    }
    return o;
}
void parseHtml(Elem* into, const ustr& h) {
    for (Elem* e : into->kids) e->up = nullptr;
    into->kids.clear();
    Elem* at = into;
    const auto add = [&](Elem* e) { e->up = at, at->kids.push_back(e); };
    size_t i = 0;
    while (i < h.size()) {
        if (h[i] != '<') {
            const size_t e = std::min(h.find(u'<', i), h.size());
            Elem* t = elem("");
            t->text = entities(h.substr(i, e - i));
            add(t), i = e;
            continue;
        }
        if (h.compare(i, 4, u"<!--") == 0) { const size_t e = h.find(u"-->", i); i = e == ustr::npos ? h.size() : e + 3; continue; }
        const bool end = i + 1 < h.size() && h[i + 1] == '/';
        size_t a = i + 1 + end, b = a;
        std::string tag;
        while (b < h.size() && ((h[b] | 32) >= 'a' && (h[b] | 32) <= 'z' || (h[b] >= '0' && h[b] <= '9'))) tag += char(h[b] >= 'A' && h[b] <= 'Z' ? h[b] + 32 : h[b]), ++b;
        if (tag.empty()) { Elem* t = elem(""); t->text = u"<"; add(t), ++i; continue; }
        if (end) {
            i = std::min(h.find(u'>', b), h.size() - 1) + 1;
            Elem* e = at;
            while (e != into && e->tag != tag) e = e->up;
            if (e != into) at = e->up;
            continue;
        }
        Elem* e = elem(tag);
        for (;;) {
            while (b < h.size() && (h[b] == ' ' || h[b] == '\n' || h[b] == '\r' || h[b] == '\t' || h[b] == '/')) ++b;
            if (b >= h.size() || h[b] == '>') { ++b; break; }
            std::string n;
            while (b < h.size() && h[b] != '=' && h[b] != '>' && h[b] != ' ' && h[b] != '\n') n += char(h[b] >= 'A' && h[b] <= 'Z' ? h[b] + 32 : h[b]), ++b;
            ustr v;
            if (b < h.size() && h[b] == '=') {
                ++b;
                const char16_t q = b < h.size() ? h[b] : u'\0';
                if (q == '"' || q == '\'') { const size_t c = std::min(h.find(q, b + 1), h.size()); v = h.substr(b + 1, c - b - 1), b = c + 1; }
                else { const size_t c = std::min(h.find_first_of(u" >\n", b), h.size()); v = h.substr(b, c - b), b = c; }
            }
            if (!e->attr(n.c_str())) e->attrs.emplace_back(n, entities(v));
        }
        add(e), i = b;
        if (tag != "img" && tag != "br" && tag != "input" && tag != "wbr" && tag != "hr") at = e;
    }
}
void textOf(const Elem* e, ustr* o) { if (e->tag.empty()) *o += e->text; for (const Elem* k : e->kids) textOf(k, o); }

// A selector: "#app .swatches .on", "#app a, #app button", "[data-part=\"x\"]"
struct Part { std::string tag, id, cls, attr; ustr val; bool has = false; };
std::vector<std::vector<Part>> selector(const ustr& s) {
    std::vector<std::vector<Part>> all(1);
    Part p;
    bool any = false;
    const auto done = [&] { if (any) all.back().push_back(p); p = Part(), any = false; };
    const auto word = [&](size_t& i) { std::string w; while (i < s.size() && s[i] < 128 && (isalnum(int(s[i])) || s[i] == '-' || s[i] == '_')) w += char(s[i++]); return w; };
    for (size_t i = 0; i < s.size();) {
        const char16_t c = s[i];
        if (c == ' ') done(), ++i;
        else if (c == ',') done(), all.emplace_back(), ++i;
        else if (c == '#') ++i, p.id = word(i), any = true;
        else if (c == '.') ++i, p.cls = word(i), any = true;
        else if (c == '[') {
            ++i, p.attr = word(i), any = true;
            if (i < s.size() && s[i] == '=') { const size_t q = s[i + 1] == '"', e = s.find(q ? u"\"]" : u"]", i); p.has = true, p.val = s.substr(i + 1 + q, e - i - 1 - q), i = e + q; }
            i = std::min(s.find(u']', i), s.size() - 1) + 1;
        } else { const size_t a = i; p.tag = word(i), any = true; if (i == a) ++i; }
    }
    done();
    return all;
}
bool fits(Elem* e, const Part& p) {
    if (e->tag.empty() || (!p.tag.empty() && e->tag != p.tag) || (!p.cls.empty() && !e->is(p.cls.c_str()))) return false;
    if (!p.id.empty()) { const ustr* i = e->attr("id"); if (!i || js::utf8(*i) != p.id) return false; }
    if (!p.attr.empty()) { const ustr* a = e->attr(p.attr.c_str()); if (!a || (p.has && *a != p.val)) return false; }
    return true;
}
bool matches(Elem* e, const std::vector<Part>& l) {
    if (l.empty() || !fits(e, l.back())) return false;
    size_t k = l.size() - 1;
    for (Elem* u = e->up; k && u; u = u->up) if (fits(u, l[k - 1])) --k;
    return k == 0;
}
void collect(Elem* root, const std::vector<std::vector<Part>>& sel, std::vector<Elem*>* out, bool one) {
    for (Elem* e : root->kids) {
        if (one && !out->empty()) return;
        for (const auto& l : sel) if (matches(e, l)) { out->push_back(e); break; }
        if (one && !out->empty()) return;
        collect(e, sel, out, one);
    }
}

// ---- the world of one app --------------------------------------------------------------------------------------------
struct Row : paint::Line { Elem* e = nullptr; };
struct World {
    js::Vm vm;
    std::string app;
    Elem *doc, *main, *toast, *cur = nullptr;
    Value keepDoc, keepCur, keepWin;
    std::vector<ustr> hist{u""};
    size_t at = 0;
    bool dirty = false, moved = false, gone = false, said = false, hashed = false;
    ustr html, toastWas;  // (tools: what the page wrote)
    std::map<std::string, std::vector<Value*>> heard;  // phone.on, window.addEventListener
    std::map<int, Value*> calls;                       // asked of the script: what to do with the answer
    int nextCall = 1, pageNo = 0;
    std::vector<Row> rows;
    float scroll = 0;     // where the page stands
    bool follow = true;   // the chosen row stays in sight
    bool byMouse = false; // the pointer chose it: the page stays where it is
    std::vector<paint::Place> places;  // where the rows are in the picture
    int drawnNo = 0;
    bool rtl = false;     // written from right to left
    ustr title, sub;
    std::map<ustr, ustr> words;  // translated already
    Value* hold(const Value& v) { Value* p = new Value(v); vm.keep(p); return p; }
    explicit World(const std::string& id);
    ~World() {}
    void pump();
};
Value nat(js::Native f) { return Value(js::native(std::move(f))); }
Value arg(Value* a, int n, int k) { return k < n ? a[k] : Value(); }
void out(const std::string& s) { std::lock_guard<std::mutex> g(g_lock); if (g_out.size() < 64) g_out.push_back(s); }
std::string jq(const ustr& s) { return js::utf8(js::quote(s)); }

void takeOut(Elem* e) {
    if (!e->up) return;
    auto& l = e->up->kids;
    l.erase(std::remove(l.begin(), l.end(), e), l.end());
    e->up = nullptr, W->dirty = true;
}
bool inDoc(const Elem* e) { while (e && e != W->doc) e = e->up; return e != nullptr; }
bool presses(const Elem* e) { return (e->tag == "a" && e->attr("href")) || (e->tag == "button" && !e->attr("disabled")); }
void setCur(Elem* e) { if (W->cur != e) W->cur = e, W->keepCur = e ? Value(e) : Value(), W->moved = true; }

bool Elem::hostGet(js::Str* key, Value* o) {
    const std::string n = js::utf8(key->text());
    Elem* const me = this;
    const auto fn = [&](js::Native f) { *o = nat(std::move(f)); return true; };
    const auto str = [&](const char* a) { const ustr* v = attr(a); *o = Value(js::str(v ? *v : ustr())); return true; };
    if (n == "getAttribute") return fn([me](Value, Value* a, int c) { const ustr* v = me->attr(js::say(arg(a, c, 0)).c_str()); return v ? Value(js::str(*v)) : Value::null(); });
    if (n == "textContent") { ustr t; textOf(this, &t); *o = Value(js::str(t)); return true; }
    if (n == "dataset") {
        if (!data) {
            data = js::object();
            for (const auto& a : attrs)
                if (a.first.compare(0, 5, "data-") == 0) {
                    std::string k;
                    for (size_t i = 5; i < a.first.size(); ++i) if (a.first[i] == '-' && i + 1 < a.first.size()) k += char(toupper(a.first[++i])); else k += a.first[i];
                    data->put(js::atom(k.c_str()), Value(js::str(a.second)));
                }
        }
        *o = Value(data);
        return true;
    }
    if (n == "classList") {
        if (!cls) {
            cls = js::object();
            const auto change = [me](const std::string& c, bool on) {
                const bool was = me->is(c.c_str());
                if (was == on) return;
                ustr now;
                if (const ustr* a = me->attr("class")) { size_t i = 0; while (i < a->size()) { const size_t e = std::min(a->find(u' ', i), a->size()); const ustr w = a->substr(i, e - i); if (!w.empty() && js::utf8(w) != c) now += (now.empty() ? u"" : u" ") + w; i = e + 1; } }
                if (on) now += (now.empty() ? u"" : u" ") + js::wide(c);
                me->setAttr("class", now), W->dirty = true;
            };
            cls->put(js::atom("add"), nat([change](Value, Value* a, int c) { for (int k = 0; k < c; ++k) change(js::say(a[k]), true); return Value(); }));
            cls->put(js::atom("remove"), nat([change](Value, Value* a, int c) { for (int k = 0; k < c; ++k) change(js::say(a[k]), false); return Value(); }));
            cls->put(js::atom("contains"), nat([me](Value, Value* a, int c) { return Value::boolean(me->is(js::say(arg(a, c, 0)).c_str())); }));
            cls->put(js::atom("toggle"), nat([me, change](Value, Value* a, int c) { const std::string w = js::say(arg(a, c, 0)); change(w, c > 1 ? js::truthy(a[1]) : !me->is(w.c_str())); return Value(); }));
        }
        *o = Value(cls);
        return true;
    }
    if (n == "setAttribute") return fn([me](Value, Value* a, int c) { me->setAttr(js::say(arg(a, c, 0)), js::toStr(arg(a, c, 1))); return Value(); });
    if (n == "removeAttribute") return fn([me](Value, Value* a, int c) { const std::string k = js::say(arg(a, c, 0)); auto& l = me->attrs; l.erase(std::remove_if(l.begin(), l.end(), [&](const std::pair<std::string, ustr>& x) { return x.first == k; }), l.end()); return Value(); });
    if (n == "hasAttribute") return fn([me](Value, Value* a, int c) { return Value::boolean(me->attr(js::say(arg(a, c, 0)).c_str()) != nullptr); });
    if (n == "remove") return fn([me](Value, Value*, int) { takeOut(me); return Value(); });
    if (n == "focus") return fn([me](Value, Value*, int) { if (presses(me) && inDoc(me)) setCur(me); return Value(); });
    if (n == "scrollIntoView" || n == "addEventListener" || n == "blur") return fn([](Value, Value*, int) { return Value(); });
    if (n == "querySelector" || n == "querySelectorAll") {
        const bool one = n.size() == 13;
        return fn([me, one](Value, Value* a, int c) {
            std::vector<Elem*> l;
            collect(me, selector(js::toStr(arg(a, c, 0))), &l, one);
            if (one) return l.empty() ? Value::null() : Value(l[0]);
            js::Arr* r = js::array();
            for (Elem* e : l) r->a.push_back(Value(e));
            return Value(r);
        });
    }
    if (n == "parentNode") { *o = up ? Value(up) : Value::null(); return true; }
    if (n == "tagName") { std::string t = tag; for (char& c : t) c = char(toupper(c)); *o = Value(js::str(t.c_str())); return true; }
    if (n == "value" || n == "id" || n == "href" || n == "src" || n == "innerHTML") return str(n.c_str());
    if (n == "style") { *o = Value(js::object()); return true; }
    if (n == "dir") { *o = Value(js::str(W->rtl ? "rtl" : "ltr")); return true; }
    if (this == W->doc) {
        if (n == "activeElement") { *o = W->cur && inDoc(W->cur) ? Value(W->cur) : Value::null(); return true; }
        if (n == "documentElement" || n == "body" || n == "head") { *o = Value(this); return true; }
        if (n == "getElementById") return fn([](Value, Value* a, int c) { Part p; p.id = js::say(arg(a, c, 0)); std::vector<Elem*> l; collect(W->doc, {{p}}, &l, true); return l.empty() ? Value::null() : Value(l[0]); });
    }
    return false;
}
bool Elem::hostSet(js::Str* key, const Value& v) {
    const std::string n = js::utf8(key->text());
    if (n == "innerHTML") { const ustr h = js::toStr(v); if (this == W->main) W->html = h; parseHtml(this, h), W->dirty = true; return true; }
    if (n == "textContent") {
        for (Elem* e : kids) e->up = nullptr;
        kids.clear();
        Elem* t = elem("");
        t->text = js::toStr(v), t->up = this, kids.push_back(t), W->dirty = true;
        return true;
    }
    if (n == "src" || n == "value" || n == "id") { setAttr(n, js::toStr(v)), W->dirty = true; return true; }
    if (n == "dir") { W->rtl = js::say(v) == "rtl"; return true; }
    return n == "lang" || n == "style" || n == "scrollTop";
}

// The address: what's behind the #
ustr hashText(const ustr& s) {  // as a browser writes it
    ustr t = s;
    const size_t k = t.find(u'#');
    if (k == ustr::npos) t = u"#" + t;
    else t = t.substr(k);
    ustr o;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] > ' ' && t[i] < 127 && t[i] != '"' && t[i] != '<' && t[i] != '>' && t[i] != '`') { o += t[i]; continue; }
        const bool two = t[i] >= 0xD800 && t[i] < 0xDC00 && i + 1 < t.size();
        for (const char c : js::utf8(std::u16string_view(t).substr(i, two ? 2 : 1))) { char b[4]; snprintf(b, sizeof b, "%%%02X", static_cast<unsigned char>(c)); o += ustr(b, b + 3); }
        i += two;
    }
    return o == u"#" ? ustr() : o;
}
void visit(const ustr& to, bool replace) {
    const ustr h = hashText(to);
    if (h == W->hist[W->at]) return;
    if (replace) W->hist[W->at] = h;
    else W->hist.resize(W->at + 1), W->hist.push_back(h), ++W->at;
    W->hashed = true;
}
void step(int by) {
    const int to = int(W->at) + by;
    if (to < 0 || to >= int(W->hist.size())) return;
    const ustr was = W->hist[W->at];
    W->at = size_t(to);
    if (was != W->hist[W->at]) W->hashed = true;
}
struct Location : js::Obj {
    Location() { k = K::Host; }
    bool hostGet(js::Str* key, Value* o) override {
        const std::string n = js::utf8(key->text());
        if (n == "hash") { *o = Value(js::str(W->hist[W->at])); return true; }
        if (n == "href") { *o = Value(js::str(u"vl:" + W->hist[W->at])); return true; }
        if (n == "replace") { *o = nat([](Value, Value* a, int c) { visit(js::toStr(arg(a, c, 0)), true); return Value(); }); return true; }
        return false;
    }
    bool hostSet(js::Str* key, const Value& v) override { if (js::utf8(key->text()) == "hash") visit(js::toStr(v), false); return true; }
};
bool fire(const std::string& name, const Value& v) {  // false: somebody said no (preventDefault)
    const auto it = W->heard.find(name);
    if (it == W->heard.end()) return true;
    bool stopped = false;
    for (Value* f : std::vector<Value*>(it->second)) {
        try { js::call(*f, Value(), {v}); } catch (const js::Throw& t) { g_log("a page: " + name + ": " + js::say(t.v)); }
        if (v.isObj()) stopped = stopped || js::truthy(v.o->own(js::atom("stopped")));
    }
    return !stopped;
}
Value event(const char* type) {
    js::Obj* e = js::object();
    e->put(js::atom("type"), Value(js::str(type)));
    e->put(js::atom("preventDefault"), nat([](Value self, Value*, int) { if (self.isObj()) self.o->put(js::atom("stopped"), Value::boolean(true)); return Value(); }));
    return Value(e);
}

// A home design another player shared, or a file the page asks for
Value fileCall(const std::string& op, Value* a, int n) {
    const std::string name = js::say(arg(a, n, 1));
    for (const auto& f : kFiles) {
        if (name != f.name) continue;
        const std::wstring path = g_dir + L"\\" + w16(js::wide(f.file));
        if (op == "file.read") { std::string t; return js::resolved(readFile(path, &t) ? Value(js::str(js::wide(t))) : Value::null()); }
        if (op == "file.append" && f.append) return writeFile(path, js::say(arg(a, n, 2)), true) ? js::resolved(Value::boolean(true)) : js::rejected("can't write " + name);
    }
    return js::rejected("no file " + name);
}

const char kAround[] = R"JS(
function XMLHttpRequest() {
  this.open = (m, u) => { this.u = u; };
  this.send = () => { const t = vlWeb(this.u); this.status = t === null ? 404 : 200; this.responseText = t === null ? '' : t; };
}
function MutationObserver() { this.observe = () => {}; this.disconnect = () => {}; }
window.vlSimple = true;
window.vlWords = function (s) { return typeof langText === 'function' ? langNum(langText(s)).replace(/\u2066/g, '\u202a').replace(/\u2069/g, '\u202c') : s; };
const AbortSignal = { timeout: () => null };
const fetch = () => Promise.reject(new Error('not on the simple phone'));
const console = { log: (x) => phone.log(x), warn: (x) => phone.log(x), error: (x) => phone.log(x) };
)JS";

World::World(const std::string& id) : app(id) {
    W = this;
    vm.log = [this](const std::string& s) { g_log("the " + app + " page: " + s); };
    doc = elem("html"), main = elem("main"), toast = elem("div");
    keepDoc = Value(doc);
    vm.keep(&keepDoc), vm.keep(&keepCur), vm.keep(&keepWin);
    main->setAttr("id", u"app"), toast->setAttr("id", u"toast");
    main->up = toast->up = doc, doc->kids = {main, toast};
    vm.def("document", Value(doc));
    Location* loc = new Location;
    js::adopt(loc);
    vm.def("location", Value(static_cast<js::Obj*>(loc)));
    js::Obj* win = js::object();
    keepWin = Value(win);
    win->put(js::atom("location"), Value(static_cast<js::Obj*>(loc)));
    win->put(js::atom("scrollY"), Value(0)), win->put(js::atom("innerHeight"), Value(603));
    const Value listen = nat([this](Value, Value* a, int n) { heard[js::say(arg(a, n, 0))].push_back(hold(arg(a, n, 1))); return Value(); });
    win->put(js::atom("addEventListener"), listen);
    win->put(js::atom("scrollTo"), nat([](Value, Value*, int) { return Value(); }));
    vm.def("window", Value(win));
    js::Obj* h = js::object();
    h->put(js::atom("back"), nat([](Value, Value*, int) { step(-1); return Value(); }));
    h->put(js::atom("go"), nat([](Value, Value* a, int n) { step(int(js::toNum(arg(a, n, 0)))); return Value(); }));
    h->put(js::atom("replaceState"), nat([](Value, Value* a, int n) { W->hist[W->at] = hashText(js::toStr(arg(a, n, 2))); return Value(); }));
    vm.def("history", Value(h));
    // what the player marked (favorites) is kept in a small file
    js::Obj* store = js::object();
    const std::wstring kept = g_dir + L"\\simple-phone.json";
    store->put(js::atom("getItem"), nat([kept](Value, Value* a, int n) {
        std::string t;
        if (!readFile(kept, &t)) return Value::null();
        try { const Value v = js::parseJson(js::wide(t)); const Value x = v.isObj() ? js::get(v, js::atom(js::say(arg(a, n, 0)).c_str())) : Value(); return x.undef() ? Value::null() : x; } catch (const js::Throw&) { return Value::null(); }
    }));
    store->put(js::atom("setItem"), nat([kept](Value, Value* a, int n) {
        std::string t;
        Value v;
        if (readFile(kept, &t)) { try { v = js::parseJson(js::wide(t)); } catch (const js::Throw&) {} }
        if (!v.isObj()) v = Value(js::object());
        js::set(v, js::atom(js::say(arg(a, n, 0)).c_str()), Value(js::str(js::toStr(arg(a, n, 1)))));
        ustr o = u"{";
        for (const auto& x : v.o->p) o += (o.size() > 1 ? u"," : u"") + js::quote(x.first->text()) + u":" + js::quote(js::toStr(x.second));
        if (!g_fixedClock) writeFile(kept, js::utf8(o + u"}"), false);
        return Value();
    }));
    vm.def("localStorage", Value(store));
    js::Obj* phone = js::object();
    phone->put(js::atom("on"), nat([this](Value, Value* a, int n) { heard["phone:" + js::say(arg(a, n, 0))].push_back(hold(arg(a, n, 1))); return Value(); }));
    phone->put(js::atom("log"), nat([this](Value, Value* a, int n) { vm.log(js::say(arg(a, n, 0))); return Value(); }));
    phone->put(js::atom("close"), nat([this](Value, Value*, int) { gone = true; return Value(); }));
    phone->put(js::atom("call"), nat([this](Value, Value* a, int n) {
        const std::string fn = js::say(arg(a, n, 0));
        if (fn.compare(0, 5, "file.") == 0) return fileCall(fn, a, n);
        std::string args;
        for (int k = 1; k < n; ++k) args += (k > 1 ? "," : "") + jq(js::toStr(a[k]));
        const int no = nextCall++;  // for the script: {"t":"reply"} brings the answer
        Value give;
        const Value maker = nat([&give](Value, Value* b, int m) { give = arg(b, m, 0); return Value(); });
        const Value made = js::call(js::get(keepWin, js::atom("vlPromise")), Value(), {maker});
        calls[no] = hold(give);
        out("{\"t\":\"call\",\"id\":" + std::to_string(no) + ",\"app\":\"" + app + "\",\"fn\":" + jq(js::wide(fn)) + ",\"args\":[" + args + "]}");
        return made;
    }));
    vm.def("phone", Value(phone));
    vm.def("vlWeb", [](Value, Value* a, int n) {  // a file of the pages' own: apps.json, lang/de-DE.txt
        ustr u = js::toStr(arg(a, n, 0));
        if (u.find(u"..") != ustr::npos || u.find(u':') != ustr::npos) return Value::null();
        for (char16_t& c : u) if (c == '/') c = '\\';
        std::string t;
        return readFile(g_dir + L"\\app\\" + w16(u), &t) ? Value(js::str(js::wide(noBom(t)))) : Value::null();
    });
    if (g_fixedClock) {
        js::Obj* date = js::object();
        date->put(js::atom("now"), nat([](Value, Value*, int) { return Value(g_fixedClock); }));
        vm.def("Date", Value(date));
    }
    try {
        vm.run(js::wide(kAround), "the phone");
        vm.run(u"window.vlPromise = (f) => new Promise((r, no) => f((ok, v) => ok ? r(v) : no(new Error(v))));", "the phone");
        std::string list, lang, code;
        readFile(g_dir + L"\\app\\apps.json", &list);
        vm.def("vlApps", Value(js::str(js::wide(noBom(list)))));
        vm.def("vlApp", Value(js::str(id.c_str())));
        vm.run(u"const APP = (() => { let l = []; try { l = JSON.parse(vlApps); } catch (e) {} const a = l.find((x) => x.id === vlApp) || { id: vlApp, label: 'Vice Living', theme: 'green', photos: '' };"
               u" return { id: a.id, title: a.label, theme: a.theme, photos: '/' + (a.photos || 'none') + '/' }; })(); window.vlTheme = APP.theme;", "the phone");
        if (readFile(g_dir + L"\\app\\lang.js", &lang)) vm.run(js::wide(noBom(lang)), "lang.js");
        if (!readFile(g_dir + L"\\app\\app.js", &code)) js::fail("app.js isn't there");
        vm.run(js::wide(noBom(code)), "app.js");
    } catch (const js::Throw& t) {
        g_log("the " + id + " page could not start: " + js::say(t.v));
        ustr h = u"<header class=\"hd\"><h1>Vice Living</h1></header><div class=\"empty\">This app could not start here. What went wrong is in VISE's log.</div>";
        parseHtml(main, h), dirty = true;
    }
}

// ---- from elements to rows -------------------------------------------------------------------------------------------
ustr shown(const ustr& s) {  // in the player's language
    if (s.find_first_not_of(u" \n\r\t\u00a0") == ustr::npos) return s.empty() ? s : ustr(u" ");
    const auto it = W->words.find(s);
    if (it != W->words.end()) return it->second;
    ustr o = s;
    try { o = js::toStr(js::call(js::get(W->keepWin, js::atom("vlWords")), Value(), {Value(js::str(s))})); } catch (const js::Throw&) {}
    if (W->words.size() > 4000) W->words.clear();
    return W->words[s] = o;
}
void gather(const Elem* e, ustr* o) {
    if (e->tag.empty()) { *o += shown(e->text); return; }
    if (e->tag == "br") { *o += u'\n'; return; }
    if (e->tag == "img" || e->tag == "input" || e->is("chev")) return;
    const bool block = e->tag == "div" || e->tag == "p" || e->tag == "small";
    if (block && !o->empty() && o->back() != '\n') *o += u'\n';
    for (const Elem* k : e->kids) gather(k, o);
    if (block && !o->empty() && o->back() != '\n') *o += u'\n';
}
ustr clean(const ustr& s) {  // one space where there are several, none at the ends
    ustr o;
    for (char16_t c : s) {
        const bool gap = c == ' ' || c == '\t' || c == '\r' || c == 0xA0;
        if (c == 0xFE0E || c == 0xFE0F) continue;
        if (gap && (o.empty() || o.back() == ' ' || o.back() == '\n')) continue;
        if (c == '\n') { while (!o.empty() && o.back() == ' ') o.pop_back(); if (o.empty() || (o.size() > 1 && o.back() == '\n' && o[o.size() - 2] == '\n')) continue; }
        o += gap ? u' ' : c;
    }
    while (!o.empty() && (o.back() == ' ' || o.back() == '\n')) o.pop_back();
    return o;
}
ustr words(const Elem* e) { ustr o; if (e) gather(e, &o); return clean(o); }
const Elem* inside(const Elem* e, const char* cls) { for (const Elem* k : e->kids) { if (k->is(cls)) return k; if (const Elem* x = inside(k, cls)) return x; } return nullptr; }
const Elem* tagged(const Elem* e, const char* tag) { for (const Elem* k : e->kids) { if (k->tag == tag) return k; if (const Elem* x = tagged(k, tag)) return x; } return nullptr; }
ustr picture(const Elem* e) {  // the file of its picture, inside the phone's folder; "" without one
    const Elem* i = e->tag == "img" ? e : tagged(e, "img");
    const ustr* s = i ? i->attr("src") : nullptr;
    if (!s || s->empty() || (*s)[0] != '/' || s->find(u"..") != ustr::npos) return ustr();
    ustr p = s->substr(1, s->find(u'?') == ustr::npos ? ustr::npos : s->find(u'?') - 1);
    if (p.find(u'%') != ustr::npos) {
        std::string o;
        const std::string t = js::utf8(p);
        for (size_t k = 0; k < t.size(); ++k) if (t[k] == '%' && k + 2 < t.size()) o += char(strtol(t.substr(k + 1, 2).c_str(), nullptr, 16)), k += 2; else o += t[k];
        p = js::wide(o);
    }
    return p;
}
ustr dyeOf(const Elem* e) {
    const Elem* ph = e->is("ph") || e->is("hero") ? e : inside(e, "ph");
    const ustr* s = ph ? ph->attr("style") : nullptr;
    const size_t k = s ? s->find(u"background:#") : ustr::npos;
    return k == ustr::npos ? ustr() : s->substr(k + 11, 7);
}
struct Flat {
    std::vector<Row>& l;
    int grid = 0;
    using List = std::vector<ustr>;
    void put(const List& v, Elem* e = nullptr, int g = 0, int cols = 1, const ustr& pic = ustr()) { Row r; r.v = v, r.e = e, r.can = e != nullptr, r.grid = g, r.cols = cols, r.pic = pic; l.push_back(r); }
    static List j(std::initializer_list<ustr> w) { return List(w); }
    static ustr mark(const Elem* e) { const Elem* s = e ? tagged(e, "span") : nullptr; return words(s); }  // the letter where a photo would be
    void text(const ustr& t, const char16_t* kind) { if (!t.empty()) put(j({u"t", kind, t})); }
    static ustr card(const Elem* c) {  // a playing card: "10♥"
        ustr t = words(c);
        t.erase(std::remove(t.begin(), t.end(), u' '), t.end());
        return c->is("back") ? ustr(u"\u25a0") : t;
    }
    static ustr hand(const Elem* e) { ustr o; for (const Elem* k : e->kids) if (k->is("pc")) o += (o.empty() ? u"" : u" ") + card(k); return o; }
    void cells(Elem* e, int cols) {
        ++grid;
        const ustr shape = e->is("tall") ? u"t" : e->is("fit") ? u"f" : u"";
        for (Elem* k : e->kids) {
            if (!presses(k)) continue;
            if (k->is("pcb")) { const Elem* c = inside(k, "pc"); put(j({u"c", c ? card(c) : ustr(), u"", k->is("away") ? u"ko" : u"k", u"", u""}), k, grid, cols); continue; }
            const Elem *t = inside(k, "t"), *s = inside(k, "l"), *ph = inside(k, "ph");
            const ustr pic = picture(k), line = words(s);
            const ustr name = t ? words(t) : ph ? ustr() : words(k);
            put(j({u"c", name, line, shape + (k->is("on") ? u"o" : u""), dyeOf(k), mark(ph)}), k, grid, cols, pic);
        }
    }
    static bool plain(const Elem* e) {  // nothing in it stands on a line of its own or can be pressed
        for (const Elem* k : e->kids) if (k->tag == "div" || k->tag == "img" || k->tag == "header" || k->tag == "input" || k->tag == "p" || presses(k) || !plain(k)) return false;
        return true;
    }
    void each(Elem* e) { for (Elem* k : std::vector<Elem*>(e->kids)) one(k); }
    void one(Elem* e) {
        if (e->tag.empty()) { text(clean(shown(e->text)), u"l"); return; }
        if (e->is("hd")) { W->title = words(tagged(e, "h1")), W->sub = words(inside(e, "sub")); return; }
        if (e->tag == "input") {  // (there are letters to press below it)
            const ustr *v = e->attr("value"), *h = e->attr("placeholder");
            if (v && !v->empty()) put(j({u"t", u"x", *v}));
            else if (h) put(j({u"t", u"x", u"\u2014", u"h"}));
            return;
        }
        if (presses(e)) {
            const ustr pic = picture(e);
            const ustr f = pic.empty() ? u"" : u"p";
            if (e->is("card")) put(j({u"r", words(inside(e, "t")), words(inside(e, "p")), words(inside(e, "l")), f + u"m", words(inside(e, "bd")), mark(inside(e, "ph"))}), e, 0, 1, pic);
            else if (e->is("row")) put(j({u"r", words(inside(e, "grow")), words(inside(e, "r")), u"", f + (e->is("done") ? u"y" : e->is("goal") ? u"g" : u""), u""}), e, 0, 1, pic);
            else if (e->is("line")) { ustr t = words(e); if (!t.empty() && t.back() == 0x203A) t = clean(t.substr(0, t.size() - 1)); put(j({u"r", t, u"", u"", f + u"q", u""}), e, 0, 1, pic); }
            else put(j({u"b", words(e), e->is("sv-destructive") ? u"d" : e->is("sv-outline") ? u"o" : u""}), e);
            return;
        }
        if (e->is("sec")) { const ustr t = words(e); if (!t.empty()) put(j({u"s", t})); return; }
        if (e->is("facts")) {
            List o{u"f"};
            for (const Elem* k : e->kids) { const Elem* b = tagged(k, "b"); ustr rest; for (const Elem* x : k->kids) if (x != b) gather(x, &rest); o.push_back(words(b)), o.push_back(clean(rest)); }
            put(o);
            return;
        }
        if (e->is("tiles")) { cells(e, e->is("swatches") ? 5 : e->is("three") ? 3 : 2); return; }
        if (e->is("keys")) { cells(e, 7); return; }
        if (e->is("pcs")) { if (tagged(e, "button")) cells(e, 5); else { const ustr h = hand(e); if (!h.empty()) put(j({u"t", u"c", h})); } return; }
        if (e->is("seat")) {
            const Elem *who = e->kids.empty() ? nullptr : e->kids[0], *h = inside(e, "pcs"), *did = tagged(e, "small");
            put(j({u"k", words(tagged(who ? who : e, "b")) + (did && !words(did).empty() ? u" \u00b7 " + words(did) : ustr()), (h ? hand(h) + u"  " : ustr()) + words(tagged(e, "em"))}));
            return;
        }
        if (e->is("steps")) { int n = 0, of = 0; for (const Elem* k : e->kids) if (k->tag == "i") ++of, n += k->is("done"); put(j({u"m", u"", u"", js::toStr(Value(of ? double(n) / of : 0))})); return; }
        if (e->is("stock")) {
            const Elem *s = inside(e, "sum"), *b = nullptr;
            for (const Elem* k : e->kids) if (k->tag == "i") b = tagged(k, "b");
            const ustr* w = b ? b->attr("style") : nullptr;
            const size_t k = w ? w->find(u"width:") : ustr::npos;
            const double part = k == ustr::npos ? 0 : atof(js::utf8(w->substr(k + 6)).c_str()) / 100.0;
            ustr a, r;
            if (s) pair(s, &a, &r);
            put(j({u"m", a, r, js::toStr(Value(part)), e->is("low") ? u"low" : e->is("hot") ? u"hot" : u""}));
            return;
        }
        if (e->is("sum") || e->is("pot")) { ustr a, b; pair(e, &a, &b); put(j({u"k", a, b})); return; }
        if (e->is("hero") || e->tag == "img") {
            const ustr p = picture(e);
            put(j({u"i", p, dyeOf(e), e->tag == "img" ? u"f" : e->is("whole") ? u"w" : e->is("fit") ? u"c" : u"", mark(e)}), nullptr, 0, 1, p);
            return;
        }
        if (e->is("price")) { text(words(e), e->is("owed") ? u"w" : u"p"); return; }
        if (e->is("note")) { text(words(e), u"n"); return; }
        if (e->is("empty")) { text(words(e), u"e"); return; }
        if (e->is("said")) { text(words(e), u"q"); return; }
        if (e->is("hero-name")) { text(words(e), u"p"); return; }
        if (plain(e)) { text(words(e), u"l"); return; }
        each(e);
    }
    static void pair(const Elem* e, ustr* a, ustr* b) {  // the last part stands on the right
        size_t last = e->kids.size();
        for (size_t k = 0; k < e->kids.size(); ++k) if (!e->kids[k]->tag.empty()) last = k;
        for (size_t k = 0; k < e->kids.size(); ++k) gather(e->kids[k], k == last ? b : a);
        *a = clean(*a), *b = clean(*b);
    }
};
void missing(Elem* e) {  // pictures that aren't there: as a browser does, the page decides (another picture, or none)
    for (size_t k = 0; k < e->kids.size(); ++k) {
        Elem* i = e->kids[k];
        if (i->tag != "img") { missing(i); continue; }
        for (int t = 0; t < 3 && i->up; ++t) {
            const ustr p = picture(i);
            if (!p.empty() && isFile(g_dir + L"\\" + w16(p))) break;
            const ustr* on = i->attr("onerror");
            if (!on) { takeOut(i); break; }
            try { W->vm.handler(*on, Value(i)); } catch (const js::Throw&) { takeOut(i); }
            if (t == 2 && i->up) takeOut(i);
        }
        if (k < e->kids.size() && e->kids[k] != i) --k;
    }
}
const struct { const char* name; uint32_t color, deep; } kThemes[] = {{"green", 0x3dd68c, 0x15803d}, {"violet", 0xa78bfa, 0x6d28d9}, {"rose", 0xfb7185, 0xbe123c}, {"red", 0xf87171, 0xbe123c}, {"blue", 0x60a5fa, 0x1d4ed8},
    {"orange", 0xfb923c, 0xc2410c}, {"yellow", 0xfbbf24, 0xa16207}, {"teal", 0x2dd4bf, 0x0f766e}, {"steel", 0xa8b6cc, 0x475569}};
size_t focusRow() { for (size_t i = 0; i < W->rows.size(); ++i) if (W->rows[i].e && W->rows[i].e == W->cur) return i; return size_t(-1); }
// ---- the picture -----------------------------------------------------------------------------------------------------
// One picture of 690 x 1206, as the phone program makes them; in strips of 512 x 256 where the game can only take small ones (the PS5).
std::wstring g_frames;     // where they go: <game folder>\scripts\vice_living\frames
std::atomic<bool> g_strips{false};
// How long a press takes to its picture, for the log when an app closes
struct Took { double asked = 0, sum = 0, most = 0; int n = 0; } g_took;
double msNow() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t), QueryPerformanceFrequency(&f); return double(t.QuadPart) * 1000 / double(f.QuadPart); }
void tookOver(const std::string& app) {
    char b[160];
    if (g_took.n) snprintf(b, sizeof b, "%s: %d pictures, %.0f ms from a press to its picture, %.0f ms at most", app.c_str(), g_took.n, g_took.sum / g_took.n, g_took.most), note(b);
    g_took = Took{};
}
int g_seq = 1000000;  // (always newer than the phone program's)
std::vector<uint32_t> g_px, g_last;
struct Strip { std::string path; int id = 0, w = 0, h = 0; };
std::vector<Strip> g_strip;  // the file of each strip on show
std::deque<std::wstring> g_files;  // written, oldest first
constexpr char kFrames[] = "vice_living/frames/";
bool writeNew(const std::string& name, const std::string& bytes) {
    const std::wstring to = g_frames + L"\\" + std::wstring(name.begin(), name.end());
    if (name[0] == 's') {  // a strip: the same names again and again, written straight away
        if (writeFile(to, bytes, false)) return true;
        return g_log("a strip could not be written (error " + std::to_string(GetLastError()) + ")"), false;
    }
    if (!writeFile(to + L".tmp", bytes, false) || !MoveFileExW((to + L".tmp").c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        g_log("a page's picture could not be written (error " + std::to_string(GetLastError()) + ")");
        return false;
    }
    g_files.push_back(to);
    return true;
}
void paintPage(float* scroll, std::vector<uint32_t>* px, int w, int h) {
    World& o = *W;
    paint::Page p;
    for (const Row& r : o.rows) p.rows.push_back(&r);
    const size_t f = focusRow();
    p.focus = f == size_t(-1) ? -1 : int(f);
    p.title = o.title, p.sub = o.sub, p.toast = o.toastWas, p.dir = g_dir, p.rtl = o.rtl, p.follow = o.follow, p.places = &o.places;
    const std::string theme = js::say(o.keepWin.o->own(js::atom("vlTheme")));
    for (const auto& t : kThemes) if (theme == t.name) p.color = t.color, p.deep = t.deep;
    px->resize(size_t(w) * size_t(h));
    paint::draw(p, scroll, px->data(), w, h);
}
void sendPage() {
    const bool strips = g_strips;
    const int w = strips ? 498 : 690, h = strips ? 870 : 1206;
    paintPage(&W->scroll, &g_px, w, h);
    const bool first = g_last.size() != g_px.size();
    if (!first && g_px == g_last) return;
    const int seq = ++g_seq;
    std::string m;
    if (!strips && glass::on()) glass::page(g_px.data(), w, h, seq, true);  // (v1.31) no file, no new texture
    else if (!strips) {
        // A size of its own for every picture (issue #33, see own_size.rs): gray beyond the page, which the script doesn't draw.
        const int n = seq + int(GetCurrentProcessId() % 97) * 7, fw = w + n % 15, fh = h + n / 15 % 139;
        const std::string name = "f" + std::to_string(seq) + ".png";
        if (!writeNew(name, paint::png(g_px.data(), w, h, fw, fh))) return;
        m = std::string("\"path\":\"") + kFrames + name + "\",\"w\":" + std::to_string(fw) + ",\"h\":" + std::to_string(fh);
    } else {
        // At most 512 x 256 each, and no size again for 255 pictures: here too, VISE may show an older one of the same size.
        constexpr int kHigh = 240;
        static int s_n = 0;
        g_strip.resize(size_t((h + kHigh - 1) / kHigh));
        for (size_t i = 0; i < g_strip.size(); ++i) {
            const int y = int(i) * kHigh, sh = std::min(kHigh, h - y);
            const uint32_t* const from = &g_px[size_t(y) * size_t(w)];
            if (first || g_strip[i].path.empty() || s_n - g_strip[i].id > 18 || memcmp(from, &g_last[size_t(y) * size_t(w)], size_t(w) * size_t(sh) * 4)) {
                // 24 names, used again and again: a PS5's loader has room for 256 written files in all, and a deleted one keeps its place.
                const std::string name = "s" + std::to_string(s_n % 24) + ".png";
                Sleep(0);  // (there, threads take turns with the game)
                const int k = s_n++ % 255, fw = w + k % 15, fh = sh + k / 15 % 17;
                if (!writeNew(name, paint::png(from, w, sh, fw, fh))) return;
                g_strip[i].path = kFrames + name, g_strip[i].id = s_n, g_strip[i].w = fw, g_strip[i].h = fh;
            }
            m += std::string(i ? "," : "\"parts\":[") + "{\"id\":" + std::to_string(g_strip[i].id) + ",\"path\":\"" + g_strip[i].path + "\",\"y\":" + std::to_string(y) + ",\"h\":" + std::to_string(sh) + ",\"pw\":" + std::to_string(g_strip[i].w) + ",\"ph\":" + std::to_string(g_strip[i].h) + "}";
        }
        m += "],\"w\":" + std::to_string(w) + ",\"h\":" + std::to_string(h);
    }
    g_last = g_px;
    while (g_files.size() > 40) {  // (a strip that hasn't changed for long is still on show)
        const std::wstring old = g_files.front();
        bool used = false;
        for (const Strip& k : g_strip) used = used || (!k.path.empty() && old.find(std::wstring(k.path.begin() + sizeof(kFrames) - 1, k.path.end())) != std::wstring::npos);
        g_files.pop_front();
        if (used) g_files.push_back(old);
        else DeleteFileW(old.c_str());
    }
    if (!m.empty()) out("{\"t\":\"frame\"," + m + ",\"seq\":" + std::to_string(seq) + "}");
    if (g_took.asked > 0) { const double d = msNow() - g_took.asked; g_took.sum += d, g_took.most = std::max(g_took.most, d), ++g_took.n, g_took.asked = 0; }
}
void firstFocus() {
    World& w = *W;
    std::vector<Elem*> l;
    collect(w.main, selector(u"[autofocus=\"keep\"]"), &l, true);  // the page was made again: it says where you were
    if (!l.empty() && presses(l[0])) { l[0]->setAttr("autofocus", u""); return setCur(l[0]); }
    l.clear();
    if (w.cur && presses(w.cur) && inDoc(w.cur)) return;
    collect(w.main, selector(u"[autofocus]"), &l, true);
    if (l.empty() || !presses(l[0])) { l.clear(); for (const Row& r : w.rows) if (r.e) { l.push_back(r.e); break; } }
    setCur(l.empty() ? nullptr : l[0]);
}
void redraw() {
    World& w = *W;
    missing(w.main);
    w.rows.clear(), w.title.clear(), w.sub.clear();
    Flat f{w.rows};
    f.each(w.main);
    firstFocus();
    w.dirty = false;
    ustr t;
    if (w.toast->is("on")) textOf(w.toast, &t);
    w.toastWas = t.empty() ? t : shown(t);
}
void World::pump() {  // all that's due, then what came of it
    for (int k = 0; k < 20000; ++k) {
        if (hashed) { hashed = false, ++pageNo; fire("hashchange", event("hashchange")); continue; }
        if (!vm.idle()) break;
    }
    if (gone) return;
    bool any = said;
    for (int k = 0; k < 4 && (dirty || moved); ++k) {
        any = true;
        if (dirty) redraw();
        if (moved) { moved = false, follow = !byMouse; if (cur) fire("phone:focus", Value(cur)); while (vm.wait() == 0 && vm.idle()) {} }
    }
    said = byMouse = false;
    if (pageNo != drawnNo) drawnNo = pageNo, scroll = 0, follow = true;
    if (any) sendPage();
    vm.tidy();
}

// ---- the buttons -----------------------------------------------------------------------------------------------------
void press() {
    Elem* const e = W->cur;
    if (!e || !inDoc(e)) return;
    bool stopped = false;
    if (const ustr* on = e->attr("onclick")) {
        const Value ev = event("click");
        W->vm.def("event", ev);
        try { W->vm.handler(*on, Value(e)); } catch (const js::Throw& t) { W->vm.log("a button: " + js::say(t.v)); }
        stopped = js::truthy(ev.o->own(js::atom("stopped")));
    }
    const ustr* to = e->attr("href");
    if (!stopped && e->tag == "a" && to && !to->empty() && (*to)[0] == '#') visit(*to, false);
}
void back() {
    if (!fire("phone-back", event("phone-back"))) return;
    if (W->at > 0) step(-1);
    else W->gone = true;
}
void move(const std::string& way) {
    World& w = *W;
    std::vector<size_t> l;
    for (size_t i = 0; i < w.rows.size(); ++i) if (w.rows[i].e) l.push_back(i);
    const auto slide = [&](float by) { w.scroll = std::max(0.f, w.scroll + by), w.follow = false, w.said = true; };  // nothing more to choose that way: the page itself
    if (l.empty()) { if (way == "up" || way == "down") slide(way == "up" ? -220.f : 220.f); return; }
    const size_t f = focusRow();
    const int n = int(l.size());
    int k = 0;
    while (k < n && l[size_t(k)] != f) ++k;
    if (k == n) { setCur(w.rows[l[0]].e), w.said = true; return; }
    const auto grid = [&](int i) { return w.rows[l[size_t(i)]].grid; };
    const auto first = [&](int i) { const int g = grid(i); while (g && i > 0 && grid(i - 1) == g) --i; return i; };
    const auto last = [&](int i) { const int g = grid(i); while (g && i + 1 < n && grid(i + 1) == g) ++i; return i; };
    const int g = grid(k), cols = w.rows[f].cols, a = first(k), z = last(k);
    int to = k;
    if (way == "left" || way == "right") {
        const int by = way == "left" ? -1 : 1;
        if (g) { if (k + by >= a && k + by <= z && (k - a) / cols == (k + by - a) / cols) to = k + by; }
        else for (int s = 0; s < 6 && to + by >= 0 && to + by < n && !grid(to + by); ++s) to += by;  // six rows at once
    } else if (way == "down") {
        to = g && k + cols <= z ? k + cols : g && (z - a) / cols > (k - a) / cols ? z : z + 1;
        if (to >= n) { slide(200); return; }
    } else if (way == "up") {
        if (g && k - cols >= a) to = k - cols;
        else {
            to = a - 1;
            if (to < 0) { slide(-200); return; }
            if (grid(to)) { const int s = first(to), c = w.rows[l[size_t(to)]].cols; to = s + (to - s) / c * c; }
        }
    }
    if (to != k) setCur(w.rows[l[size_t(to)]].e), w.said = true;
}
// The mouse (issue #67): {"t":"mouse","a":"move" | "click" | "wheel","x":..,"y":..,"by":..}
std::atomic<bool> g_hoverWaits{false};
bool hover(float x, float y) {  // true: there is something to press
    World& w = *W;
    if (w.places.size() != w.rows.size()) return false;
    for (size_t i = 0; i < w.rows.size(); ++i) {
        const paint::Place& p = w.places[i];
        if (!w.rows[i].e || x < p.x || x >= p.x + p.w || y < p.y || y >= p.y + p.h) continue;
        if (w.rows[i].e != w.cur) setCur(w.rows[i].e), w.byMouse = w.said = true;
        return true;
    }
    return false;
}
std::string field(const std::string& j, const char* key) {  // of a flat message
    const std::string k = std::string("\"") + key + "\":";
    size_t p = j.find(k);
    if (p == std::string::npos) return "";
    p += k.size();
    if (p < j.size() && j[p] == '"') return j.substr(p + 1, j.find('"', p + 1) - p - 1);
    return j.substr(p, j.find_first_of(",}", p) - p);
}
// The apps, from app\apps.json. Each icon is copied to <scripts>\vice_living\icons, where VISE can load it; names in the player's language (app\lang).
void sendApps() {
    std::string list, code, words, o;
    if (!readFile(g_dir + L"\\app\\apps.json", &list)) { out("{\"t\":\"apps\",\"list\":[]}"); return; }
    if (readFile(g_dir + L"\\lang.txt", &code)) {
        while (!code.empty() && isspace(static_cast<unsigned char>(code.back()))) code.pop_back();
        if (code.size() == 5 && code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-") == std::string::npos) readFile(g_dir + L"\\app\\lang\\" + std::wstring(code.begin(), code.end()) + L".txt", &words);
    }
    const std::wstring icons = g_frames.substr(0, g_frames.find_last_of(L'\\')) + L"\\icons";
    CreateDirectoryW(icons.c_str(), nullptr);
    try {
        const Value all = js::parseJson(js::wide(noBom(list)));
        if (!all.isObj() || all.o->k != K::Array) js::fail("apps.json");
        for (const Value& a : static_cast<js::Arr*>(all.o)->a) {
            const std::string id = js::say(js::get(a, js::atom("id"))), icon = js::say(js::get(a, js::atom("icon")));
            std::string label = js::say(js::get(a, js::atom("label")));
            const size_t at = words.find("\n" + label + " = ");
            if (at != std::string::npos) {
                const size_t from = at + label.size() + 4, end = std::min(words.find_first_of("\r\n", from), words.size());
                const ustr t = js::wide(words.substr(from, end - from));
                // the home screen has only the game's own Western letters
                if (!t.empty() && std::all_of(t.begin(), t.end(), [](char16_t c) { return c < 0x180 || c == 0x152 || c == 0x153 || c == 0x2019 || c == 0x2013 || c == 0x2026; })) label = js::utf8(t);
            }
            const std::wstring from = g_dir + L"\\" + w16(js::wide(icon)), to = icons + L"\\" + std::wstring(id.begin(), id.end()) + L".png";
            std::string png, there;
            const bool ok = icon.find("..") == std::string::npos && readFile(from, &png) && ((readFile(to, &there) && there == png) || writeFile(to, png, false));
            if (!ok) g_log("no icon for " + id);
            o += (o.empty() ? "{\"id\":" : ",{\"id\":") + jq(js::wide(id)) + ",\"label\":" + jq(js::wide(label)) + (ok ? ",\"icon\":\"vice_living/icons/" + id + ".png\"" : "") + "}";
        }
    } catch (const js::Throw& t) { g_log("apps.json: " + js::say(t.v)); }
    out("{\"t\":\"apps\",\"simple\":true,\"list\":[" + o + "]}");
}
void command(std::unique_ptr<World>* w, const std::string& m) {
    const std::string t = field(m, "t");
    if (t == "hello" || t == "apps") {  // (values need a world: a quiet one)
        std::unique_ptr<js::Vm> own;
        if (!*w) own.reset(new js::Vm);
        sendApps();
        return;
    }
    if (t == "open") {
        g_last.clear();
        const std::string app = field(m, "app");
        w->reset();
        W = nullptr;
        w->reset(new World(app));
        return;
    }
    if (t == "close" || t == "quit") { w->reset(); W = nullptr; return; }
    if (t == "mouse") {
        const std::string what = field(m, "a");
        if (what == "move") g_hoverWaits = false;
        if (!*w) return;
        const float x = float(atof(field(m, "x").c_str())), y = float(atof(field(m, "y").c_str()));
        if (what == "move") hover(x, y);
        else if (what == "click") { if (hover(x, y)) press(), fire("phone:pad", Value(js::str("a"))); }
        else if (what == "wheel") W->scroll = std::max(0.f, W->scroll - float(atof(field(m, "by").c_str())) * 80.f), W->follow = false, W->said = true;
        return;
    }
    if (!*w) return;
    if (t == "again") { g_last.clear(), (*w)->said = true; return; }
    if (t == "pad") {
        const std::string b = field(m, "b");
        if (b == "a") press();
        else if (b == "b") back();
        else if (b == "up" || b == "down" || b == "left" || b == "right") move(b);
        fire("phone:pad", Value(js::str(b.c_str())));
    } else if (t == "reply") {
        const auto it = W->calls.find(atoi(field(m, "id").c_str()));
        if (it == W->calls.end()) return;
        Value v;
        try { v = js::get(js::parseJson(js::wide(m)), js::atom("v")); } catch (const js::Throw&) {}
        try { js::call(*it->second, Value(), {Value::boolean(field(m, "ok") != "false"), v}); } catch (const js::Throw&) {}
        W->vm.unkeep(it->second);
        delete it->second;
        W->calls.erase(it);
    }
}
// No memory left, or another thing nobody counted on: the app closes, the game goes on.
void fell(std::unique_ptr<World>* w, const char* why) {
    note(std::string("the page stopped: ") + why);
    if (*w) (*w)->gone = true;
}
DWORD WINAPI run(void*) {
    std::unique_ptr<World> w;
    while (!g_quit) {
        double wait = w ? w->vm.wait() : -1;
        WaitForSingleObject(g_wake, wait < 0 ? 1000 : DWORD(std::min(1000.0, std::ceil(wait))));
        for (;;) {
            std::string m;
            { std::lock_guard<std::mutex> g(g_lock); if (g_in.empty()) break; m = g_in.front(), g_in.pop_front(); }
            if (w && m.find("\"t\":\"close\"") != std::string::npos) tookOver(w->app);
            g_took.asked = m.find("\"t\":\"pad\"") != std::string::npos || m.find("\"t\":\"open\"") != std::string::npos ? msNow() : 0;
            try { command(&w, m); if (w) w->pump(); } catch (const std::exception& e) { fell(&w, e.what()); }
            if (w && w->gone) break;
        }
        try { if (w) w->pump(); } catch (const std::exception& e) { fell(&w, e.what()); }
        if (w && w->gone) { const std::string app = w->app; tookOver(app), w.reset(), W = nullptr; out("{\"t\":\"exit\",\"app\":\"" + app + "\"}"); }
    }
    w.reset();
    W = nullptr;
    paint::done();
    return 0;
}
}  // namespace

void start(const std::wstring& phoneDir, const std::wstring& scripts, bool strips) {
    if (g_thread) { g_strips = strips; return; }
    g_strips = strips, g_frames = scripts + L"\\vice_living\\frames";
    for (const std::wstring& d : {scripts, scripts + L"\\vice_living", g_frames}) CreateDirectoryW(d.c_str(), nullptr);
    WIN32_FIND_DATAW fd;  // what the last run left
    const HANDLE f = strips ? INVALID_HANDLE_VALUE : FindFirstFileW((g_frames + L"\\*.png").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) { do DeleteFileW((g_frames + L"\\" + fd.cFileName).c_str()); while (FindNextFileW(f, &fd)); FindClose(f); }
    g_dir = phoneDir, g_log = &note, g_quit = false;
    if (!g_wake) g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 4 << 20, &run, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
}
void note(const std::string& line) { std::lock_guard<std::mutex> g(g_lock); if (g_out.size() < 64) g_out.push_back(line.empty() || line[0] != '{' ? line : " " + line); }
void stop() {
    if (!g_thread) return;
    g_quit = true, SetEvent(g_wake);
    WaitForSingleObject(g_thread, 3000);
    CloseHandle(g_thread), g_thread = nullptr;
}
bool hovering() { return g_hoverWaits.exchange(true); }
void send(const std::string& json) {
    { std::lock_guard<std::mutex> g(g_lock); if (g_in.size() < 64) g_in.push_back(json); }
    if (g_wake) SetEvent(g_wake);
}
bool next(std::string* json) {
    std::lock_guard<std::mutex> g(g_lock);
    if (g_out.empty()) return false;
    *json = g_out.front(), g_out.pop_front();
    return true;
}
std::string listed(const std::vector<ustr>& v) { std::string o = "["; for (const ustr& s : v) o += (o.size() > 1 ? "," : "") + jq(s); return o + "]"; }
void settle() { for (int k = 0; k < 50000 && W->vm.wait() == 0; ++k) W->vm.idle(); }
std::unique_ptr<World> g_tool;
void toolPage(const std::wstring& phoneDir, const std::string& app, const std::string& hash) {
    g_dir = phoneDir, g_fixedClock = 1767225600000.0;
    std::unique_ptr<World>& w = g_tool;
    if (!w || w->app != app) {
        w.reset(), W = nullptr;
        g_log = [](const std::string& s) { fprintf(stderr, "%s\n", s.c_str()); };
        w.reset(new World(app));
        settle();
    }
    w->gone = false, w->hist = {hashText(js::wide(hash))}, w->at = 0, w->html.clear(), w->hashed = false, w->dirty = true, w->cur = nullptr, w->keepCur = Value(), w->scroll = 0;
    fire("hashchange", event("hashchange"));
    settle();
}
std::string check(const std::wstring& phoneDir, const std::string& app, const std::string& hash, bool rows) {
    toolPage(phoneDir, app, hash);
    World* const w = W;
    std::string o = js::utf8(w->html);
    if (rows) { redraw(); o = js::utf8(w->title) + "\n" + js::utf8(w->sub); for (const Row& r : w->rows) o += "\n" + listed(r.v) + (r.e ? " *" : "") + (r.grid ? " g" + std::to_string(r.grid) + "/" + std::to_string(r.cols) : ""); }
    w->vm.tidy();
    return o;
}
std::string look(const std::wstring& phoneDir, const std::string& app, const std::string& hash, const std::string& buttons, bool strips) {
    toolPage(phoneDir, app, hash);
    const auto step = [&] { for (int k = 0; k < 4 && (W->dirty || W->moved || W->hashed); ++k) { if (W->hashed) W->hashed = false, W->scroll = 0, fire("hashchange", event("hashchange")); settle(); if (W->dirty) redraw(); W->moved = false; } };
    step();
    const int w = strips ? 498 : 690, h = strips ? 870 : 1206;
    std::vector<uint32_t> px;
    paintPage(&W->scroll, &px, w, h);
    for (char c : buttons) {
        if (c == 'a') press(); else if (c == 'b') back(); else W->follow = true, move(c == 'u' ? "up" : c == 'd' ? "down" : c == 'l' ? "left" : "right");
        step(), paintPage(&W->scroll, &px, w, h);
    }
    return paint::png(px.data(), w, h, w, h, false);
}
}  // namespace pages
