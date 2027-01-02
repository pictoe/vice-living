// A small JavaScript engine (v1.30), made for Vice Living's own phone pages and nothing else: it runs phone\app\app.js inside the game where the phone
// program can't (a console, Linux without WebView2) or isn't wanted (a slow PC). One Vm at a time, on one thread. Written for Vice Living; no outside code.
// Left out: classes, generators, getters, labels, tagged templates, modules. tools\pages_check says when a page uses something it doesn't know.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace js {
using ustr = std::u16string;
struct Vm;
struct Str;
struct Obj;
extern Vm* vm;

struct Cell {  // whatever the collector looks after
    Cell* next = nullptr;
    bool mark = false;
    virtual ~Cell() {}
    virtual void trace() {}
    virtual size_t bytes() const { return sizeof(Cell); }
};
enum class T : uint8_t { Undef, Null, Bool, Num, Str, Obj };
struct Value {
    T t = T::Undef;
    union { double n; bool b; Str* s; Obj* o; Cell* c; };
    Value() : n(0) {}
    Value(double v) : t(T::Num), n(v) {}
    Value(int v) : t(T::Num), n(v) {}
    Value(Str* v) : t(T::Str), n(0) { s = v; }
    Value(Obj* v) : t(T::Obj), n(0) { o = v; }
    static Value boolean(bool v) { Value x; x.t = T::Bool, x.b = v; return x; }
    static Value null() { Value x; x.t = T::Null; return x; }
    bool undef() const { return t == T::Undef; }
    bool nil() const { return t == T::Undef || t == T::Null; }
    bool isStr() const { return t == T::Str; }
    bool isObj() const { return t == T::Obj; }
};
struct Str : Cell {
    mutable ustr v;
    mutable Str *l = nullptr, *r = nullptr;  // two halves, not yet put together
    uint32_t len = 0;
    bool atom = false;  // a property's name: there is only one of each
    const ustr& text() const { if (l) flat(); return v; }
    void flat() const;
    void trace() override;
    size_t bytes() const override { return sizeof(Str) + v.capacity() * 2; }
};
enum class K : uint8_t { Plain, Array, Func, Map, Set, Promise, Regex, Error, Host };
struct Obj : Cell {
    K k = K::Plain;
    std::vector<std::pair<Str*, Value>> p;
    std::unordered_map<Str*, uint32_t>* ix = nullptr;
    ~Obj() override { delete ix; }
    int at(Str* key) const;
    bool has(Str* key) const { return at(key) >= 0; }
    Value own(Str* key) const { const int i = at(key); return i < 0 ? Value() : p[size_t(i)].second; }
    void put(Str* key, Value v);
    void drop(Str* key);
    virtual bool hostGet(Str*, Value*) { return false; }        // (things of the page: pages.cpp)
    virtual bool hostSet(Str*, const Value&) { return false; }
    void trace() override;
    size_t bytes() const override { return sizeof(Obj) + p.capacity() * sizeof(p[0]); }
};
struct Arr : Obj {
    std::vector<Value> a;
    Arr() { k = K::Array; }
    void trace() override;
    size_t bytes() const override { return sizeof(Arr) + a.capacity() * sizeof(Value); }
};
using Native = std::function<Value(Value self, Value* a, int n)>;
struct FnNode;
struct Env;
struct Func : Obj {
    FnNode* node = nullptr;
    Env* env = nullptr;
    Value self;
    Native nat;
    Func() { k = K::Func; }
    void trace() override;
};
struct Throw { Value v; };  // what "throw" throws, and the engine's own errors

// Making and reading values
void adopt(Cell* c);          // a thing of a kind of your own, now looked after
void reach(Cell* c);          // for its trace(): what it holds
void reach(const Value& v);
Str* str(ustr s);
Str* str(const char* s);
Str* atom(std::u16string_view s);
Str* atom(const char* s);
Obj* object();
Arr* array();
Func* native(Native f);
ustr toStr(const Value& v);
Str* toS(const Value& v);
double toNum(const Value& v);
bool truthy(const Value& v);
[[noreturn]] void fail(const std::string& what);
Value get(const Value& base, Str* key);
void set(const Value& base, Str* key, const Value& v);
Value call(const Value& fn, Value self, std::vector<Value> args);
Value parseJson(const ustr& s);
ustr quote(const ustr& s);  // as JSON writes it
ustr wide(std::string_view utf8);
std::string utf8(std::u16string_view s);
std::string say(const Value& v);  // for a log: "TypeError: ..."
Value resolved(Value v);
Value rejected(const std::string& why);

struct Vm {
    Vm();
    ~Vm();
    void def(const char* name, Value v);        // a global
    void def(const char* name, Native f) { def(name, Value(native(std::move(f)))); }
    void run(const ustr& code, const char* file);  // a whole script; throws Throw
    Value handler(const ustr& code, Value self);   // an onclick="...": `self` is its button
    bool idle();                                // one thing that's due now (a promise's rest, a timer); false: nothing
    double wait() const;                        // ms until the next timer; -1: none
    void tidy();                                // between two things: memory nobody uses any more
    void keep(Value* v) { kept.push_back(v); }  // a value the outside holds on to
    void unkeep(Value* v);
    size_t cells = 0;
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::vector<Value*> kept;
    struct In;
    In* in;
};
double clockMs();  // since 1970, as Date.now()
}  // namespace js
