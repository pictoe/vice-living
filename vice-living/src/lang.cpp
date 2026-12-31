// Vice Living - languages (v1.23). phone\app\lang\<code>.txt has a line for each text: "English = translation", with {0}, {1}... for
// what changes in it (a price, a name). The phone page reads the same file (app\lang.js). What the mod shows in the world is put
// together in English and translated here, right before it's drawn: the log, the saves and the phone's requests stay as they were,
// and a text nobody has translated yet shows in English. Names of cars, clothes and furniture are the game's own.
#include "addons.h"
#include "lang.h"
#include "kerosene.h"

#include <unordered_map>

namespace phone { std::string js(const std::string& s); }

namespace lang {
namespace {
struct Shape { std::vector<std::string> lit; std::vector<int> num; std::vector<char> digits; std::string to; size_t len = 0; };  // lit[0] {num[0]} lit[1] {num[1]} ...; digits: {0#}, a number only
std::unordered_map<std::string, std::string> g_exact, g_seen;
std::vector<Shape> g_shapes;
std::string g_code, g_name, g_choice;
bool g_begun = false;
std::wstring folder() { return util::dataDir() + L"phone\\app\\lang\\"; }
std::wstring choicePath() { return util::dataDir() + L"language.ini"; }

std::vector<std::string> all() {
    std::vector<std::string> v;
    WIN32_FIND_DATAW d;
    const HANDLE f = FindFirstFileW((folder() + L"*.txt").c_str(), &d);
    if (f == INVALID_HANDLE_VALUE) return v;
    do {
        const std::string n = util::toUtf8(d.cFileName);
        if (n.size() == 9) v.push_back(n.substr(0, 5));  // xx-XX.txt
    } while (FindNextFileW(f, &d));
    FindClose(f);
    std::sort(v.begin(), v.end());
    return v;
}
// The file for that language: that very one, else another of the same tongue (es-ES gets es-MX), else none
std::string fileFor(const std::string& mine) {
    std::string near2;
    for (const std::string& c : all()) {
        if (c == mine) return c;
        if (c.substr(0, 2) == mine.substr(0, 2)) near2 = c;
    }
    return near2;
}
std::string automatic() {  // Windows' own language
    wchar_t w[LOCALE_NAME_MAX_LENGTH] = {};
    return LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), w, LOCALE_NAME_MAX_LENGTH, 0) ? fileFor(util::toUtf8(w)) : "";
}
std::string region() {  // the language of the dates and numbers: an English Windows in Russia has Russian ones (#48)
    wchar_t w[LOCALE_NAME_MAX_LENGTH] = {};
    return GetUserDefaultLocaleName(w, LOCALE_NAME_MAX_LENGTH) ? fileFor(util::toUtf8(w)) : "";
}
std::string nameOf(const std::string& code) {  // as it calls itself: the file's first line
    for (const std::string& l : util::readLines(folder() + util::toWide(code) + L".txt"))
        if (l.size() > 2 && l[0] == '#') return util::trim(l.substr(1));
    return code;
}
bool split(const std::string& s, Shape& out) {  // the text's {0}, {1#}...: false if it has none
    size_t a = 0;
    for (size_t p = s.find('{'); p != std::string::npos; p = s.find('{', p + 1)) {
        if (p + 2 >= s.size() || s[p + 1] < '0' || s[p + 1] > '9') continue;
        const bool digits = s[p + 2] == '#' && p + 3 < s.size() && s[p + 3] == '}';
        if (!digits && s[p + 2] != '}') continue;
        out.lit.push_back(s.substr(a, p - a)), out.num.push_back(s[p + 1] - '0'), out.digits.push_back(digits), a = p + (digits ? 4 : 3);
    }
    out.lit.push_back(s.substr(a));
    for (const std::string& l : out.lit) out.len += l.size();
    return !out.num.empty();
}
bool number(const std::string& t) {  // $1,250.50, -3, 12
    const size_t a = !t.empty() && strchr("$+-", t[0]) ? 1 : 0;
    return a < t.size() && t[a] >= '0' && t[a] <= '9' && t.find_first_not_of("0123456789.,", a) == std::string::npos;
}
bool fits(const Shape& s, const std::string& t, std::vector<std::string>& got) {
    const std::string &first = s.lit.front(), &last = s.lit.back();
    if (t.size() < s.len || t.compare(0, first.size(), first) != 0 || t.compare(t.size() - last.size(), last.size(), last) != 0) return false;
    size_t a = first.size();
    const size_t end = t.size() - last.size();
    got.clear();
    for (size_t i = 1; i + 1 < s.lit.size(); ++i) {
        const size_t p = t.find(s.lit[i], a);
        if (p == std::string::npos || p + s.lit[i].size() > end) return false;
        got.push_back(t.substr(a, p - a)), a = p + s.lit[i].size();
    }
    got.push_back(t.substr(a, end - a));
    for (size_t i = 0; i < got.size(); ++i) if (s.digits[i] && !number(got[i])) return false;
    return true;
}
// "Un café": the first letter large, in the alphabets we have (Latin with its accents, Cyrillic; Turkish i gets its dot)
std::string large(std::string s) {
    if (s.empty()) return s;
    const unsigned char a = (unsigned char)s[0], b = s.size() > 1 ? (unsigned char)s[1] : 0;
    if (a == 'i' && g_code.compare(0, 2, "tr") == 0) return "\xC4\xB0" + s.substr(1);
    if (a >= 'a' && a <= 'z') s[0] = char(a - 32);
    else if ((a == 0xC3 && b >= 0xA0 && b != 0xB7 && b < 0xBF) || (a == 0xD0 && b >= 0xB0 && b < 0xC0)) s[1] = char(b - 32);
    else if (a == 0xD1 && b >= 0x80 && b < 0x90) s[0] = char(0xD0), s[1] = char(b + 32);
    else if (a == 0xC5 && b == 0x9F) s[1] = char(0x9E);  // Turkish s with its tail
    return s;
}
std::string whole(const std::string& t, int depth) {
    auto e = g_exact.find(t);
    if (e != g_exact.end()) return e->second;
    if (!t.empty() && t[0] >= 'A' && t[0] <= 'Z') {  // "An iced coffee" at the start of a sentence is "an iced coffee" in the list
        e = g_exact.find(char(t[0] + 32) + t.substr(1));
        if (e != g_exact.end()) return large(e->second);
    }
    if (depth > 4) return t;
    std::vector<std::string> got;
    for (const Shape& s : g_shapes) {
        if (!fits(s, t, got)) continue;
        std::string out;
        for (size_t i = 0; i < s.to.size(); ++i) {
            if (s.to[i] == '{' && i + 2 < s.to.size() && s.to[i + 2] == '}') {
                for (size_t k = 0; k < s.num.size(); ++k) if (s.num[k] == s.to[i + 1] - '0') { out += whole(got[k], depth + 1); break; }
                i += 2;
            } else out += s.to[i];
        }
        return out;
    }
    return t;
}
// A prompt line is a few texts in a row: "E:  Sit down      Hold E:  Put it in storage"
std::string line(const std::string& t) {
    size_t p = t.find("      ");
    if (p != std::string::npos) {
        size_t q = p;
        while (q < t.size() && t[q] == ' ') ++q;
        return line(t.substr(0, p)) + t.substr(p, q - p) + line(t.substr(q));
    }
    if (g_exact.count(t)) return g_exact[t];
    p = t.find(" \xC2\xB7 ");
    if (p != std::string::npos) return line(t.substr(0, p)) + " \xC2\xB7 " + line(t.substr(p + 4));
    p = t.find(":  ");
    if (p != std::string::npos && p > 0) return whole(t.substr(0, p), 0) + ":  " + line(t.substr(p + 3));
    return whole(t, 0);
}
void read(const std::string& code) {
    g_code = code, g_name.clear(), g_exact.clear(), g_seen.clear(), g_shapes.clear();
    util::writeFile(util::dataDir() + L"phone\\lang.txt", code);  // (the phone host names the app tiles by it, from the next start on)
    if (code.empty()) return;
    int n = 0;
    std::vector<std::string> all = util::readLines(folder() + util::toWide(code) + L".txt");
    const size_t ours = all.size();
    std::string theirs;
    for (const addon::Folder& a : addon::on()) {  // (v1.26) an add-on's own texts; what the mod itself says stays as it is
        const std::vector<std::string> its = util::readLines(a.dir + L"lang\\" + util::toWide(code) + L".txt");
        all.insert(all.end(), its.begin(), its.begin() + std::ptrdiff_t(std::min<size_t>(its.size(), 2000)));
    }
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string l = util::trim(all[i]);
        if (i >= ours && (l.empty() || l[0] == '#')) continue;
        if (l.empty()) continue;
        if (l[0] == '#') { if (g_name.empty() && l.size() > 2) g_name = util::trim(l.substr(1)); continue; }
        const size_t eq = l.find(" = ");
        if (eq == std::string::npos) continue;
        const std::string en = util::trim(l.substr(0, eq)), to = util::trim(l.substr(eq + 3));
        if (en.empty() || to.empty()) continue;
        if (i >= ours) { if (g_exact.count(en)) continue; theirs += en + " = " + to + "\n"; }
        ++n;
        Shape s;
        if (split(en, s)) s.to = to, g_shapes.push_back(std::move(s));
        else g_exact[en] = to;
    }
    // the longest first: "{0} homes for sale" before "{0} homes"
    std::stable_sort(g_shapes.begin(), g_shapes.end(), [](const Shape& a, const Shape& b) { return a.len > b.len; });
    if (!n) g_code.clear();
    util::writeFile(util::dataDir() + L"phone\\app\\lang-addons.txt", theirs);  // (the apps read it after the mod's own file)
    util::log("language: %s, %d texts", n ? code.c_str() : "English (no file for the one chosen)", n);
}
std::string shown(const char* text) { return show(text ? text : ""); }
}  // namespace

void begin() {
    if (g_begun) return;
    g_begun = true;
    util::Ini ini;
    ini.load(choicePath());
    g_choice = ini.get("language", "auto");
    read(g_choice == "auto" ? automatic() : g_choice == "en" ? "" : g_choice);
    util::g_show = shown;
}
std::string show(const std::string& t) {
    if (g_code.empty() || t.empty()) return t;
    const auto it = g_seen.find(t);
    if (it != g_seen.end()) return it->second;
    if (g_seen.size() > 2000) g_seen.clear();  // (prompts with a distance or a percent in them never end)
    return g_seen[t] = line(t);
}
// Words of both kinds in one line ("E: ...   Hold E: ...") would change places otherwise (seen in the game, 29 Dec 2026).
std::string rtl(const std::string& s) {
    for (const char c : s)
        if (const auto b = static_cast<unsigned char>(c); b >= 0xD6 && b <= 0xDB) return "\xE2\x80\xAB" + s + "\xE2\x80\xAC";  // (U+0590 to U+06FF; "right to left" and its end)
    return s;
}
void text(const char* t, float x, float y, float size, uint32_t rgba, int align) { drawText(g_code.empty() ? t : rtl(show(t)).c_str(), x, y, size, rgba, align); }
std::string code() { return g_code; }
std::string row() {
    if (g_choice == "auto" || g_choice.empty()) return "Automatic (" + (g_code.empty() ? std::string("English") : g_name) + ")";
    return g_code.empty() ? "English" : g_name;
}
std::string next() {
    std::vector<std::string> v{"auto", "en"};
    for (const std::string& c : all()) v.push_back(c);
    const auto at = std::find(v.begin(), v.end(), g_choice);
    g_choice = at == v.end() || at + 1 == v.end() ? v[0] : *(at + 1);
    util::Ini ini;
    ini.set("language", g_choice);
    ini.save(choicePath(), "# Vice Living's language: auto (Windows' own), en, or a file of phone\\app\\lang\n");
    read(g_choice == "auto" ? automatic() : g_choice == "en" ? "" : g_choice);
    return "Language: " + row();
}
std::string use(const std::string& code) {  // "auto", "en" or a file's
    const std::vector<std::string> v = all();
    if (code != "auto" && code != "en" && std::find(v.begin(), v.end(), code) == v.end()) return "That language isn't there any more";
    g_choice = code;
    util::Ini ini;
    ini.set("language", g_choice);
    ini.save(choicePath(), "# Vice Living's language: auto (Windows' own), en, or a file of phone\\app\\lang\n");
    read(code == "auto" ? automatic() : code == "en" ? "" : code);
    return "Language: " + row();
}
// For the phone: [code, its own name] of each, the choice, and the one to offer: Windows is English here, the region isn't, and nothing is chosen.
std::string json() {
    static const std::vector<std::pair<std::string, std::string>> names = [] {
        std::vector<std::pair<std::string, std::string>> v;
        for (const std::string& c : all()) v.emplace_back(c, nameOf(c));
        return v;
    }();
    static const std::string here = automatic().empty() ? region() : "";
    std::string s;
    for (const auto& n : names) s += (s.empty() ? "[" : ",[") + phone::js(n.first) + "," + phone::js(n.second) + "]";
    return ",\"langs\":[" + s + "],\"langIs\":" + phone::js(g_choice.empty() ? "auto" : g_choice) + ",\"langAsk\":" + phone::js(g_choice == "auto" || g_choice.empty() ? here : "");
}
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "next") return next();
    if (sub == "use") return use(arg);
    if (sub == "json") return json();
    if (sub == "show") return show(arg);
    if (sub == "say") { util::notify("%s", arg.c_str()); return "said"; }  // a message in the corner (tests of notes.cpp)
    if (sub == "set") { g_choice = arg; read(arg == "auto" ? automatic() : arg == "en" ? "" : arg); return row(); }  // (not kept)
    return util::fmt("%s; %zu texts, %zu with parts", row().c_str(), g_exact.size(), g_shapes.size());
}
}  // namespace lang
