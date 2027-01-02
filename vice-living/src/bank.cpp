// Leonida Account (2026-12-19, issue #4): an optional link to the bank mod of that name (a VISE Luau mod by wnonymoux-rgb,
// MIT): a bank account at the game's tellers, kept in the story save, with no upper limit. With it installed:
//  - paying: what pocket cash and BuckMe can't cover comes from the bank account;
//  - getting paid: income BuckMe can't hold goes into the bank account instead of waiting under Uncollected
//    (bank.ini income=bank sends all of it there).
// Without it nothing changes. The messages go over VISE's event bus through ViceLivingLink.asi (plugins\, link\link.cpp):
// Vice Living is a ViceHook .asi and has no VISE host table of its own, so it finds that module by its exports.
//
// Protocol 1 (JSON, every field flat):
//   -> leonida_account.hello    {"v":1,"from":"Vice Living"}                       until the bank has answered once
//   <- leonida_account.ready    {"v":1,"who":"Jason","balance":N}                  on a hello, a save load, a character change
//   -> leonida_account.request  {"v":1,"id":N,"op":"balance|take|add","amount":N,"note":"...","from":"Vice Living"}
//   <- leonida_account.reply    {"v":1,"id":N,"ok":true|false,"amount":N,"balance":N,"error":"..."}
// "take" is all or nothing: the bank refuses it (ok false) when the account holds less. Money is only booked by the
// bank: Vice Living moves the game's own money (cash, BuckMe) itself, as before.
#include "kerosene.h"
#include "config.h"
#include "worlds.h"
#include "prompts.h"
#include "lang.h"
#include <psapi.h>
#include <deque>

namespace bank {
namespace {
using NextFn = int (*)(char*, int, char*, int);
using EmitFn = int (*)(const char*, const char*);
using ReadyFn = int (*)();
NextFn g_next = nullptr;
EmitFn g_emit = nullptr;
ReadyFn g_ready = nullptr;
double g_nextFind = 0, g_nextHello = 0, g_nextRefresh = 0, g_lastHeard = -1e9, g_nextRetry = 0;
bool g_linked = false, g_loaded = false;
int64_t g_balance = -1;
std::string g_who;
int g_seq = 0;
struct Reply { bool done = false, ok = false; int64_t amount = 0, balance = -1; std::string error; };
std::map<int, Reply> g_replies;
util::Ini g_ini;

std::wstring iniPath() { return worlds::dir() + L"bank.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    g_ini.load(iniPath());
}
void saveIni() {
    g_ini.save(iniPath(), "Vice Living: the link to Leonida Account (a bank mod). income=buckme (default: only what BuckMe can't hold "
                          "goes to the bank) or bank (all of it). pending: money for the bank it hasn't booked yet");
}
int64_t pending() { load(); return _atoi64(g_ini.get("pending", "0").c_str()); }
void setPending(int64_t v) { g_ini.set("pending", std::to_string(std::max<int64_t>(0, v))), saveIni(); }

// ViceLivingLink.asi by its exports (VISE may load plugins from a copy with another file name)
void find() {
    HMODULE mods[512];
    DWORD bytes = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &bytes)) return;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < 512; ++i) {
        auto n = reinterpret_cast<NextFn>(GetProcAddress(mods[i], "VLL_Next"));
        auto e = reinterpret_cast<EmitFn>(GetProcAddress(mods[i], "VLL_Emit"));
        auto r = reinterpret_cast<ReadyFn>(GetProcAddress(mods[i], "VLL_Ready"));
        if (n && e && r) {
            g_next = n, g_emit = e, g_ready = r;
            util::log("bank: ViceLivingLink found (VISE event bus %s)", r() ? "up" : "not up");
            return;
        }
    }
}

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (uint8_t(c) < 0x20) o += ' ';
        else o += c;
    }
    return o;
}
// A field of a flat JSON object: its raw value text (a string without its quotes), "" when it isn't there
std::string field(const std::string& j, const char* key) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return "";
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return "";
    ++p;
    while (p < j.size() && (j[p] == ' ' || j[p] == '\t')) ++p;
    if (p < j.size() && j[p] == '"') {
        std::string o;
        for (size_t q = p + 1; q < j.size() && j[q] != '"'; ++q) {
            if (j[q] == '\\' && q + 1 < j.size()) ++q;
            o += j[q];
        }
        return o;
    }
    size_t q = p;
    while (q < j.size() && j[q] != ',' && j[q] != '}' && j[q] != ' ') ++q;
    return j.substr(p, q - p);
}
int64_t num(const std::string& j, const char* key, int64_t def) {
    const std::string v = field(j, key);
    if (v.empty()) return def;
    return int64_t(std::llround(strtod(v.c_str(), nullptr)));
}

bool emit(const char* name, const std::string& json) { return g_emit && g_ready && g_ready() && g_emit(name, json.c_str()) == 0; }

int request(const char* op, int64_t amount, const std::string& note) {
    const int id = ++g_seq;
    g_replies[id] = Reply{};
    if (!emit("leonida_account.request", util::fmt("{\"v\":1,\"id\":%d,\"op\":\"%s\",\"amount\":%lld,\"note\":\"%s\",\"from\":\"Vice Living\"}",
                                                    id, op, (long long)amount, esc(note).c_str()))) {
        g_replies.erase(id);
        return 0;
    }
    return id;
}

void heard(double now, const std::string& who, int64_t balance) {
    if (!g_linked) util::log("bank: Leonida Account answered (%s, %lld)", who.c_str(), (long long)balance);
    g_linked = true, g_lastHeard = now;
    if (!who.empty()) g_who = who;
    if (balance >= 0) g_balance = balance;
}

// Notes for the phone (v1.20): news arrives as a message on the game's own phone where VISE can do that (0.9.8 and
// newer), and in the corner of the screen everywhere else. One at a time: the phone shows only the newest.
constexpr double kNoteGap = 6.0;
bool g_notesOn = false;
double g_nextAsk = 0, g_nextNote = 0, g_notesHeard = 0;  // the last answer from the phone script: silence means it's gone
constexpr double kNotesSilence = 25.0;
double g_padAsked = -1e9, g_nextPad = 0;  // the pad for the phone script: see padRelay
int g_padSent = 0, g_padFor = 0, g_padTold = -1;  // the buttons last told; which opening of an app asks, and was told
bool g_mapList = false;  // our script put a "Vice Living" section in the map's list
struct Note { std::string json, plain; };
std::deque<Note> g_notes;

void read(double now) {
    char name[160], json[4096];
    for (int k = 0; k < 32; ++k) {
        const int r = g_next(name, sizeof(name), json, sizeof(json));
        if (r == 0) break;
        if (r < 0) continue;
        const std::string n = name, j = json;
        if (num(j, "v", 1) != 1) continue;  // a protocol this version doesn't know
        if (n == "vice_living.phone.notes") {
            const bool on = field(j, "ok") == "true";
            if (on != g_notesOn) util::log("bank: notes on the phone %s", on ? "on" : "off");
            g_notesOn = on, g_notesHeard = now;
            g_mapList = field(j, "map") == "true";
            continue;
        }
        if (n == "vice_living.prompt_is") { prompts::heard(field(j, "state"), field(j, "why")); continue; }
        if (n == "vice_living.world") { worlds::heard(field(j, "state"), field(j, "data"), int(num(j, "gen", 0))); continue; }
        if (n == "vice_living.phone.pad_ask") { g_padAsked = now, g_padFor = int(num(j, "n", 0)); continue; }
        if (n == "leonida_account.ready") {
            heard(now, field(j, "who"), num(j, "balance", -1));
        } else if (n == "leonida_account.reply") {
            const int id = int(num(j, "id", 0));
            heard(now, field(j, "who"), num(j, "balance", -1));
            auto it = g_replies.find(id);
            if (it == g_replies.end()) continue;  // not ours, or given up on
            it->second.done = true, it->second.ok = field(j, "ok") == "true";
            it->second.amount = num(j, "amount", 0), it->second.balance = num(j, "balance", -1), it->second.error = field(j, "error");
        }
    }
}

// Worker fiber: the reply to request `id`, waited for up to `secs`
Reply waitFor(int id, double secs) {
    const double end = util::now() + secs;
    while (util::now() < end) {
        if (g_next) read(util::now());  // also from the main script, which would otherwise wait on itself
        auto it = g_replies.find(id);
        if (it != g_replies.end() && it->second.done) {
            const Reply r = it->second;
            g_replies.erase(it);
            return r;
        }
        WAIT(0);
    }
    g_replies.erase(id);
    Reply r;
    r.error = "the bank didn't answer";
    return r;
}
}  // namespace

bool linked() { return g_linked; }
bool mapList() { return g_mapList; }
bool send(const char* name, const std::string& json) { return emit(name, json); }  // to the scripts beside us (VISE), over the same link

// Game thread: something the player should hear. As a message on the phone from `from` (`text`: their own words, a text
// message, or "" for a plain notification with `plain`); without the phone, `plain` in the corner of the screen.
// `first`: ahead of the ones still waiting.
void tell(const std::string& from, const std::string& plain, const std::string& text, bool first) {
    const std::string body = lang::show(text.empty() ? plain : text);
    if (!g_notesOn || body.size() > 240 || g_notes.size() >= 8) {  // (what a message on the phone holds)
        util::notify("%s", plain.c_str());
        return;
    }
    util::log("phone note from %s: %s", from.c_str(), body.c_str());
    Note note{"{\"from\":\"" + esc(lang::show(from)) + "\",\"body\":\"" + esc(body) + "\",\"plain\":\"" + esc(lang::show(plain)) + "\",\"sms\":" + (text.empty() ? "false" : "true") + ",\"app\":\"" +
                                (from == "Vice Living" ? "" : from.rfind("Tenants, ", 0) == 0 || from.rfind("Front desk, ", 0) == 0 || from == "Auction House" || from.rfind("Buyer, ", 0) == 0 ? "realestate" : from.rfind("Renter, ", 0) == 0 ? "cars" : "biz") + "\"}", plain};  // (app: whose tile gets a dot)
    if (first) g_notes.push_front(std::move(note));
    else g_notes.push_back(std::move(note));
}
bool phoneHere() { return g_notesOn; }  // the phone's script is there and answers (welcome.cpp)
int64_t balance() { return g_linked ? g_balance : -1; }
std::string who() { return g_who; }
bool allIncome() { g_loaded = false, load(); return util::lower(g_ini.get("income", "buckme")) == "bank"; }  // read again: edited by hand

// The waiting notes, one at a time. Without the phone script (removed, or it stopped answering) they come up in the
// corner of the screen after all.
// The pad's buttons for the phone's apps (issue #14): the phone script reads the pad through VISE, which doesn't see every
// controller with every runner. Vice Living has its own reader (XInput, ViceHook's, HID), so while an app is open (the
// script asks every second) each change goes over, and the state again five times a second while something is held.
int g_fakePad = 0;               // "bank pad": a press without a pad, to try the way over
ULONGLONG g_fakeUntil = 0;
static void padRelay(double now) {
    if (now - g_padAsked > 2.5) { g_padTold = -1; return; }
    util::Pad p{};
    DWORD front = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &front);  // a pad used in another window isn't meant for the phone
    const bool ours = front == GetCurrentProcessId();
    int b = ours && util::padState(&p) ? int(p.buttons) : 0;
    const int keys = ours ? int(config::phoneKeys()) : 0;  // (v1.30, issue #63) keys of your own, from config.ini
    b |= keys;
    if (g_fakeUntil) { if (GetTickCount64() < g_fakeUntil) b |= g_fakePad; else g_fakeUntil = 0; }
    if (g_padFor == g_padTold && b == g_padSent && (!b || now < g_nextPad)) return;
    if (!emit("vice_living.phone.pad", util::fmt("{\"v\":1,\"n\":%d,\"b\":%d,\"k\":%d}", g_padFor, b, keys ? 1 : 0))) return;
    g_padSent = b, g_padTold = g_padFor, g_nextPad = now + 0.2;
}
static void notes(double now) {
    static double last = 0;
    if (last && now - last > 1.0) g_notesHeard += now - last;  // the game stood still: nobody could answer
    last = now;
    if (vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)) {  // GET_IS_LOADING_SCREEN_ACTIVE: they wait until it's over (homes and businesses are the same in every save)
        g_notesHeard = now, g_nextNote = now + kNoteGap;
        return;
    }
    const bool up = g_ready();
    if (g_notesOn && (!up || now - g_notesHeard > kNotesSilence)) util::log("bank: notes on the phone off (%s)", up ? "no answer" : "the link is down"), g_notesOn = false;
    if (!g_notesOn && !g_notes.empty()) {
        for (const Note& n : g_notes) util::notify("%s", n.plain.c_str());
        g_notes.clear();
    }
    if (!up) return;
    if (now >= g_nextAsk) g_nextAsk = now + 10.0, emit("vice_living.phone.notes_ask", "{\"v\":1}");
    // Not within some seconds of a trip: the screen is still fading in, so it would be missed. (24 Dec: with VISE 0.9.8 and
    // 0.9.9 the game could stop when trips came every few seconds with notices in between. This makes that rarer, no more.)
    static Vector3 was{};
    static double settled = 0;
    const Vector3 at = game::coords(game::me());
    if (game::dist(at, was) > 45.f) settled = now + 12.0;  // further than anything moves between two frames
    was = at;
    if (g_notes.empty() || now < g_nextNote || now < settled) return;
    g_nextNote = now + (emit("vice_living.phone.note", g_notes.front().json) ? g_notes.pop_front(), kNoteGap : 1.0);
}

void tick(double now) {
    if (!g_next) {
        if (now < g_nextFind) return;
        g_nextFind = now + 5.0;
        find();
        if (!g_next) return;
    }
    read(now);
    notes(now);
    padRelay(now);
    if (!g_ready()) return;
    if (!g_linked && now >= g_nextHello) {
        g_nextHello = now + 10.0;
        emit("leonida_account.hello", "{\"v\":1,\"from\":\"Vice Living\"}");
    }
    if (g_linked && now >= g_nextRefresh) {  // the balance shown in the apps, and a check that the bank is still there
        g_nextRefresh = now + 15.0;
        request("balance", 0, "");
    }
    if (g_linked && now - g_lastHeard > 40.0) {
        g_linked = false;
        util::log("bank: Leonida Account stopped answering");
    }
    // money the bank hasn't booked yet: tried again every 10 s (worker fiber: waits for the answer)
    if (g_linked && now >= g_nextRetry && pending() > 0) {
        g_nextRetry = now + 10.0;
        jobs::post("bank pending", [] {
            const int64_t p = pending();
            if (p <= 0) return;
            const int id = request("add", p, "Vice Living");
            if (!id) return;
            const Reply r = waitFor(id, 4.0);
            if (r.ok) setPending(pending() - p), util::log("bank: %lld held for the bank is booked now", (long long)p);
        });
    }
    // replies nobody waits for any more (a balance refresh): dropped
    for (auto it = g_replies.begin(); it != g_replies.end();) it = it->second.done && g_replies.size() > 8 ? g_replies.erase(it) : std::next(it);
}

// Worker fiber. The amount taken from the account: `amount`, or 0 when the bank refused or didn't answer.
int64_t take(int64_t amount, const std::string& note, std::string* why) {
    if (amount <= 0) return 0;
    if (!g_linked) { if (why) *why = "no bank"; return 0; }
    const int id = request("take", amount, note);
    if (!id) { if (why) *why = "the bank couldn't be reached"; return 0; }
    const Reply r = waitFor(id, 4.0);
    if (r.balance >= 0) g_balance = r.balance;
    if (!r.ok) { if (why) *why = r.error.empty() ? "the bank refused" : r.error; return 0; }
    util::log("bank: took %lld for \"%s\", the account holds %lld", (long long)r.amount, note.c_str(), (long long)r.balance);
    return r.amount == amount ? amount : 0;
}
// Worker fiber. Into the account; when the bank doesn't book it now, it's held (bank.ini pending) and tried again until it does.
bool add(int64_t amount, const std::string& note) {
    if (amount <= 0) return true;
    load();
    const int id = g_linked ? request("add", amount, note) : 0;
    if (id) {
        const Reply r = waitFor(id, 4.0);
        if (r.balance >= 0) g_balance = r.balance;
        if (r.ok) { util::log("bank: paid in %lld for \"%s\", the account holds %lld", (long long)amount, note.c_str(), (long long)r.balance); return true; }
        util::log("bank: paying in %lld: %s; held, tried again later", (long long)amount, r.error.c_str());
    }
    setPending(pending() + amount);
    return false;
}

void news(const std::string& line);
// dev commands: bank state | take N | add N | hello | note [sender|their words|plain words]
std::string lab(const std::string& sub, const std::string& arg) {
    if (sub == "state")
        return util::fmt("link %s, bus %s, bank %s (%s), balance %lld, pending %lld, income to %s", g_next ? "found" : "not found",
                         g_ready && g_ready() ? "up" : "down", g_linked ? "answering" : "silent", g_who.c_str(), (long long)g_balance,
                         (long long)pending(), allIncome() ? "bank" : "BuckMe (overflow to bank)");
    if (sub == "note") {
        std::string l = arg.empty() ? "Tenants, House 1|Sorry, we're short today. You'll get double tomorrow, promise.|Your tenants at House 1 are late with the rent." : arg;
        for (char& c : l) if (c == '|') c = '\n';
        news(l);
        return g_notesOn ? "to the phone" : "in the corner (no phone notes here)";
    }
    if (sub == "pad") {
        int bits = 0, ms = 120;
        sscanf_s(arg.c_str(), "%i %i", &bits, &ms);
        g_fakePad = bits, g_fakeUntil = GetTickCount64() + ms;
        return util::fmt("pad 0x%x for %d ms", bits, ms);
    }
    if (sub == "hello") { g_nextHello = 0, g_linked = false; return "asking"; }
    if (sub == "take") { const int64_t n = _atoi64(arg.c_str()); jobs::post("bank take", [n] { std::string why; const int64_t t = take(n, "Vice Living test", &why); util::log("bank: take %lld -> %lld %s", (long long)n, (long long)t, why.c_str()); }); return "taking"; }
    if (sub == "add") { const int64_t n = _atoi64(arg.c_str()); jobs::post("bank add", [n] { add(n, "Vice Living test"); }); return "adding"; }
    return "bank state|hello|take N|add N|note [sender|words|plain]|pad BITS [ms]";
}

// One line of the day's news: "sender\ntheir own words\nplain words", with "" for no words of their own; or plain words alone.
void news(const std::string& line) {
    const size_t a = line.find('\n'), b = a == std::string::npos ? a : line.find('\n', a + 1);
    if (b == std::string::npos) return tell("Vice Living", line, "", false);
    tell(line.substr(0, a), line.substr(b + 1), line.substr(a + 1, b - a - 1), false);
}
}  // namespace bank
