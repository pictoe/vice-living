// voices.cpp: see voices.h. The game keeps every scripted line as a "conversation" known by the hash of its name; one is made,
// the people in it are added with the hash of their voice's name, and it is played. The subtitle comes by itself.
// How the calls work was read from the game's code (build 1.0.2.1); names of the calls: VISE's native list (MIT).
// Only lines the two were recorded with, each said by the one it was written for. Which line says what: the game's own subtitle tables.
#include "voices.h"

#include <map>
#include <random>

#include "clips.h"
#include "doors.h"
#include "livein.h"
#include "feelings.h"
#include "parts.h"
#include "story.h"
#include "worlds.h"

namespace homes { std::string petHomeHere(); bool screenDark(); bool voicesOn(); void setVoices(bool on); }

namespace voices {
namespace {
constexpr uint64_t kCreate = 0xA8D551A92D36E5F4ull, kAddPed = 0xBBC6A9186A260B43ull, kPlay = 0x8B8397A4EF56FD70ull;
constexpr uint64_t kIsCreated = 0x282AFA82276AFB26ull, kIsLoaded = 0x858898C820F2AB41ull, kIsPlaying = 0xD099E30AE1338986ull, kStop = 0xACBAA14528621104ull;
constexpr uint64_t kAnyConversation = 0xF9B42C6F01A39E88ull, kSpeaking = 0xA05C61368D6F8DCAull, kLastSaid = 0x897996699400483Dull;

// What fits which moment. _j: Jason says it, _l: Lucia. All of them sfh_int_fb_..., the talk the game has for the two at home.
struct Set { When when; std::vector<const char*> j, l; };
const std::vector<Set>& sets() {
    static const std::vector<Set> s = {
        // home, nobody there: "Aww, man, I'm beat." "Home sweet home." "Good to be back." "Whew." / "So tired." "Man, I am beat."
        {When::Home, {"sfh_fentr1_1_j", "sfh_fentr1a_1_j", "sfh_fentr1a_2_j", "sfh_fentr1a_4_j"}, {"sfh_fentr1_1_l", "sfh_fentr1_2_l"}},
        // home, and they came along: "Damn, you looked good out there." "You know you looked pretty good out there." "You beat?" / "Man, I am beat."
        {When::Together, {"sfh_fentr1_4_j", "sfh_fentr1a_3_j", "sfh_fentr2_2_j", "sfh_fentr1a_1_j"}, {"sfh_fentr1_2_l", "sfh_fentr1_1_l"}},
        // "How you doing, Lu?" "Hey, Lu." "Hey, babe." "Hey, how you doing?" / "Hey." "Hey, good looking." "Wassup?" "Hey, babe." "Hey, handsome."
        {When::Greet, {"gen_couple_1_j", "gen_couple_2_j", "gen_couple_3_j", "gen_move_1_j"}, {"gen_couple_1_l", "gen_couple_2_l", "gen_couple_3_l", "gen_couple_4_l", "gen_accept3_3_l"}},
        // "You and me, Lu." "We're a hell of a team, babe." "I got your back, Lu. Always." "I love you." / "Love you." "You and me Jay, we got this." "Mmm, this is nice." "How you so warm all the time?"
        {When::Hug, {"gen_flirt7_3_j", "gen_flirt7_5_j", "gen_flirt8_1_j", "gen_flirt7_2_j"}, {"gen_flirt7_2_l", "gen_flirt7_3_l", "gen_settle1_6_l", "gen_settle1_4_l"}},
        // "How you doing?" "You doing alright?" "How was your day?" "What's up?" / "You doin' alright?" "All good over here?" "What's goin' on?" "What's good?" "You good?"
        {When::Ask, {"gen_settle2_4_j", "gen_decline1_5_j", "sofa_settle2_3_j", "gen_decline1_3_j"}, {"gen_settle1_3_l", "gen_settle2_1_l", "gen_settle2_3_l", "gen_settle1_2_l", "gen_decline1_1_l"}},
        // "Ah yeah, good to sit down with ya." "Hey there, couch potato." "You look comfortable." "Vegging out, huh?" / "Hey, shift up." "Scootch up." "You comfy?" "Feels good to chill a minute, huh?"
        {When::Sofa, {"sofa_couple1_1_j", "sofa_couple1_2_j", "sofa_settle1_1_j", "sofa_settle1_3_j"}, {"sofa_couple1_1_l", "sofa_couple1_2_l", "sofa_settle1_1_l", "gen_settle1_5_l"}},
        // "Mornin'." "Hey." "Mornin'." "Morning." / "Mornin'." "Hey."
        {When::Morning, {"bed_wake_1_j", "bed_wake_3_j", "bed_wake_5_j"}, {"bed_wake_4_l", "bed_wake_5_l"}},
        {When::Woken, {"bed_wake_2_j", "bed_wake_4_j", "bed_wake_5_j"}, {"bed_wake_5_l", "bed_wake_4_l"}},
    };
    return s;
}
int g_root = 0;           // the conversation of ours that's on
double g_until = 0;       // never longer than this
double g_next = 0;        // no line of ours before
struct Later { Ped who{}; std::string name; double at = 0; } g_reply;
// Dook on the phone. The game has these for the dealers you work for in it; he's the one who picks up the phone there.
//   Goods: "Yeah, I can send somethin' your way." "Yeah. I'll send you what you need." "Most def. I'll hook you up."
//   Work: "Yeah, I got somethin' lined up. I'mma text you." "Yeah, I got somethin' for you. I'll hit you up." "Most def. I'mma hit your line."
//   Busy: "I'm doin' somethin' right now. Hit me back a lil' later."   Missed: "Hey, man, I missed the pickup." and his answer
const std::vector<std::string>& calls(Call c) {
    static const std::vector<std::string> goods = {"con_deal_job_give4", "con_deal_job_give6", "con_deal_job_give7"}, work = {"con_deal_job_give1", "con_deal_job_give2", "con_deal_job_give3"},
                                          busy = {"con_deal_dook_busy_0", "con_deal_dook_busy_1"}, missedJ = {"con_deal_dook_nomeet_j"}, missedL = {"con_deal_dook_meetfail_l"};
    return c == Call::Goods ? goods : c == Call::Work ? work : c == Call::Busy ? busy : game::lead() == 0 ? missedL : missedJ;
}
std::string g_dook = "dook";  // his voice's name
struct Phoned { std::string name; double at = 0; } g_call;
std::string g_home;       // the home you're in, as of the last look
double g_came = 0;        // since when
double g_saidHome = -1e9;
double g_woke = 0;        // you got up then; 0: long ago
std::map<std::string, size_t> g_used;  // the last one of each set

size_t roll(size_t n) { static std::mt19937 r{std::random_device{}()}; return n ? r() % n : 0; }
bool on(uint64_t f, int root) { return (vh::invoke<int>(f, root) & 0xFF) != 0; }
bool speaks(const Ped& p) { return (vh::invoke<int>(kSpeaking, p) & 0xFF) != 0; }
std::string hex(uint32_t v) { char b[16]; snprintf(b, sizeof b, "%08X", v); return b; }
bool isLucia(const Ped& p) { return (p == game::me()) == (game::lead() == 0); }  // of the two: the one you play, or the other
// The game leaves a talk open for a good while after its last word, and has room for 36 of them, its own included: ours is closed as
// soon as the line is out (seen in a test, 30 Dec: "playing" five seconds on, nobody speaking).
Ped g_who{};
bool g_spoke = false;
double g_silent = 0;
bool busy() {
    if (!g_root) return false;
    const double now = util::now();
    if (!on(kIsCreated, g_root)) g_root = 0;
    else {
        const bool talks = game::exists(g_who) && speaks(g_who);
        if (talks) g_spoke = true, g_silent = 0;
        else if (g_silent == 0) g_silent = now;
        if (now > g_until || (g_spoke && !talks && now - g_silent > 0.8)) vh::invoke<int>(kStop, g_root, FALSE, FALSE), g_root = 0;
    }
    return g_root != 0;
}
bool say(const Ped& who, bool lucia, const std::string& name) {
    if (busy() || !game::exists(who) || ENTITY::IS_ENTITY_DEAD(who)) return false;
    const int root = int(util::joaat(name.c_str()));
    if (!on(kCreate, root)) { util::log("voices: the game doesn't know %s", name.c_str()); return false; }
    vh::invoke<void>(kAddPed, root, who, int(util::joaat(lucia ? "lucia" : "jason")));
    g_root = root, g_until = util::now() + 12, g_who = who, g_spoke = false, g_silent = 0;
    vh::invoke<int>(kPlay, root);
    util::log("voices: %s: %s", lucia ? "Lucia" : "Jason", name.c_str());
    return true;
}
// A call: you, and somebody who isn't here. Nobody sees whether they're talking, so it's closed by the clock
bool phoned(const std::string& name, const std::string& voice) {
    if (busy()) return false;
    const int root = int(util::joaat(name.c_str()));
    if (!on(kCreate, root)) { util::log("voices: the game doesn't know %s", name.c_str()); return false; }
    const bool two = name.size() > 2 && (name.compare(name.size() - 2, 2, "_j") == 0 || name.compare(name.size() - 2, 2, "_l") == 0);
    if (two) vh::invoke<void>(kAddPed, root, game::me(), int(util::joaat(isLucia(game::me()) ? "lucia" : "jason")));
    vh::invoke<void>(kAddPed, root, Ped{}, int(util::joaat(voice.c_str())));
    g_root = root, g_until = util::now() + (two ? 14 : 7), g_who = Ped{}, g_spoke = false, g_silent = 0;
    vh::invoke<int>(kPlay, root);
    util::log("voices: on the phone: %s (%s)", name.c_str(), voice.c_str());
    return true;
}
std::string pick(When w, bool lucia) {
    for (const Set& s : sets())
        if (s.when == w) {
            const auto& v = lucia ? s.l : s.j;
            if (v.empty()) return "";
            size_t& last = g_used[std::to_string(int(w)) + (lucia ? "l" : "j")];  // 1-based; 0: none yet
            size_t k = roll(v.size());
            if (last && v.size() > 1 && k == last - 1) k = (k + 1) % v.size();
            last = k + 1;
            return std::string("sfh_int_fb_") + v[k];
        }
    return "";
}
}  // namespace

void woke() { g_woke = util::now(); }
bool on() { return homes::voicesOn(); }
std::string flip() {
    homes::setVoices(!on());
    if (!on()) g_reply = Later{};
    return on() ? "You two talk at home" : "Nobody talks at home";
}
static const char* whyQuiet(bool hug) {
    const Ped me = game::me();
    if (!on()) return "switched off";
    if (busy()) return "a line of ours";
    if (game::lead() < 0 || me != game::basePed()) return "another body";  // (somebody else's body has no such voice)
    if (story::on()) return "a mission";
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) return "police";
    if (ENTITY::IS_ENTITY_DEAD(me)) return "dead";
    if (clips::two && !hug) return "a hug";
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) return "the phone";
    if (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return "a switch";
    // (Not "any talk of the game's": it keeps those of street events open that happen far away, a bank robbery for one. Seen 30 Dec.)
    return speaks(me) ? "speaking" : nullptr;
}
bool quiet(bool hug) { return whyQuiet(hug) != nullptr; }
bool about(When w, const Ped& them) {
    const double now = util::now();
    if (now < g_next || quiet(w == When::Hug)) return false;
    const Ped me = game::me();
    const bool two = game::exists(them) && !(them == me);
    if (two && speaks(them)) return false;
    if (two && feelings::level() <= feelings::Cool && w != When::Woken) {  // (v1.29) no "Hey, good looking" now: a "You good?", or nothing at all
        if (feelings::level() == feelings::Distant || w == When::Hug || w == When::Sofa) return false;
        w = When::Ask;
    }
    Ped first = me, second = them;
    if (w == When::Greet || w == When::Ask || w == When::Woken || (w == When::Hug && roll(2)) || (w == When::Sofa && roll(2))) std::swap(first, second);  // they begin
    if (!game::exists(first)) return false;
    if (!say(first, isLucia(first), pick(w, isLucia(first)))) return false;
    g_next = now + 6;
    // an answer: always to a greeting and in the morning, now and then on the sofa; a question ("How was your day?") stays with you
    if (two && (w == When::Greet || w == When::Morning || (w == When::Sofa && roll(3) == 0) || (w == When::Hug && roll(2))))
        g_reply = {second, pick(w, isLucia(second)), now + 0.9};
    return true;
}
void call(Call c) {
    if (!on() || game::lead() < 0 || game::me() != game::basePed()) return;
    const auto& v = calls(c);
    g_call = {v[roll(v.size())], util::now() + 0.9};
}
void tick(double now) {
    static double look = 0;
    busy();
    if (g_call.at > 0 && now >= g_call.at) {  // (with the phone in your hand: that's where he is)
        const Phoned p = std::exchange(g_call, Phoned{});
        if (now < p.at + 5 && !story::on() && !speaks(game::me()) && PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()) == 0) phoned(p.name, g_dook);
    }
    if (g_reply.at > 0 && now >= g_reply.at) {
        if (now > g_reply.at + 9 || !on() || story::on() || !game::exists(g_reply.who)) g_reply = Later{};
        else if (!busy() && !speaks(game::me())) {
            const Later r = g_reply;
            g_reply = Later{};
            if (game::dist(game::coords(r.who), game::coords(game::me())) < 14.f) say(r.who, isLucia(r.who), r.name);
        }
    }
    if (now < look) return;
    look = now + 0.3;
    if (g_woke > 0 && now - g_woke > 1.0 && !homes::screenDark()) {  // "Mornin'": to somebody who's up as well
        const Ped p = livein::person();
        if (now - g_woke > 40) g_woke = 0;
        else if (game::exists(p) && livein::awake() && game::dist(game::coords(p), game::coords(game::me())) < 10.f && about(When::Morning, p)) g_woke = 0;
    }
    // coming home: a door just closed behind you, not a trip across the map while the game still builds the place
    const std::string here = homes::petHomeHere();
    if (here != g_home) g_home = here, g_came = now;
    if (here.empty() || g_came <= 0 || now - g_came < 2.2 || homes::screenDark()) return;
    if (now - g_came > 12) { g_came = -1; return; }
    if (now - g_saidHome < 240) { g_came = -1; return; }  // in and out of the door: once is enough
    const Ped p = livein::person();
    const bool there = game::exists(p) && livein::awake() && game::dist(game::coords(p), game::coords(game::me())) < 13.f;
    if (about(there ? (livein::follows() ? When::Together : When::Greet) : When::Home, there ? p : Ped{})) g_saidHome = now, g_came = -1;
}
std::string lab(const std::string& sub, const std::string& arg) {
    const size_t sp = arg.find(' ');
    const std::string name = arg.substr(0, sp), more = sp == std::string::npos ? "" : arg.substr(sp + 1);
    if (sub == "try") {
        const int root = int(util::joaat(name.c_str()));
        const bool made = on(kCreate, root);
        if (made) vh::invoke<int>(kStop, root, FALSE, FALSE);
        return name + (made ? " is known" : " isn't known");
    }
    if (sub == "say") {
        const Ped who = more == "partner" ? (game::exists(livein::person()) ? livein::person() : homes::gamePartner()) : game::me();
        if (!game::exists(who)) return "nobody there";
        return say(who, isLucia(who), name) ? "said by " + std::string(isLucia(who) ? "Lucia" : "Jason") : "the game said no";
    }
    if (sub == "call") {  // voice call NAME [VOICE]
        if (!more.empty()) g_dook = more;
        return phoned(name, g_dook) ? "calling" : "the game said no";
    }
    if (sub == "whose") {  // voice whose MODEL: the voice somebody of that model has, from the nearest one
        const uint64_t key = util::modelKey(name);
        for (const auto& o : doors::poolPeds()) { const Entity e = doors::handleOfPed(o); if (e.valid() && !(e == game::me()) && game::modelOf(e) == key) return hex(vh::invoke<uint32_t>(0xAB0564C417F0A05Full, e)); }
        return "nobody like that here";
    }
    if (sub == "moment") {
        g_next = 0;
        const Ped p = livein::person();
        const char* const q = whyQuiet(false);
        const bool ok = about(When(std::clamp(atoi(arg.c_str()), 0, 7)), p);
        return std::string(ok ? "said" : q ? std::string("quiet now: ") + q : "nothing") + (game::exists(p) ? ", they're here" : ", alone") + (g_reply.at > 0 ? ", an answer comes: " + g_reply.name : "");
    }
    if (sub == "fresh") { g_saidHome = -1e9, g_next = 0, g_reply = Later{}; return "as if nobody had said a word"; }
    if (sub == "off" || sub == "on") return (sub == "off") == on() ? flip() : "as it is";
    if (sub == "here")
        return "ours " + std::to_string(busy()) + " loaded " + std::to_string(g_root && on(kIsLoaded, g_root)) + " playing " + std::to_string(g_root && on(kIsPlaying, g_root)) +
               ", me speaking " + std::to_string(speaks(game::me())) + ", them " + std::to_string(game::exists(livein::person()) && speaks(livein::person())) + ", last said " +
               hex(vh::invoke<uint32_t>(kLastSaid, game::me())) + ", home " + (g_home.empty() ? "-" : g_home) + (quiet() ? std::string(", quiet: ") + whyQuiet(false) : "");
    return "voice try NAME | say NAME [me|partner] | here | moment 0-7 | fresh | on | off";
}
}  // namespace voices
