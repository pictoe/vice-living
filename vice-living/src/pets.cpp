// Vice Living - Pets (2026-12-20): animals you buy in the Pets phone app. The shop is ViceLiving\pets.txt
// (category|model|label|price|fights|how many coats; made by character-creator\tools\pets_data.py from the game's own animal models).
// Pets are shared by Jason and Lucia, as homes are, and are kept in ViceLiving\pets.ini.
//
// A pet either lives in one of your homes or goes with you:
//   - at home: it's there when you're inside that home, walking about near the spot where you come in;
//   - with you (at most 3 at a time): it follows you, rides along in your car (hidden, fixed to it: this game won't seat
//     an animal), and is brought back to you after a trip, when it falls behind or when it's stuck;
//   - at a pet, E / D-pad right pets it (a dog barks back); hold E sends it home, or takes it along.
// Pets never die and don't flee: they're invincible, their health is topped up, and they ignore the game's fear events.
// A pet that fights (pets.txt says which: the bigger dogs and the bull) goes for whoever fights you. A ped with a gun that
// fights a pet is turned on you instead (if it's fighting you too) or stopped, so only fists and melee are turned on a pet.
#include "config.h"
#include "worlds.h"
#include "career.h"
#include "kerosene.h"
#include "parts.h"
#include "engine.h"
#include "built.h"
#include "clips.h"

#include <algorithm>
#include <cmath>

namespace homes {  // homes.cpp
bool payFor(int64_t price, std::string* how);
std::string cantAfford(int64_t price);
void refundTo(int64_t amount);
std::string moneyText(int64_t v);
std::string homeLabel(const std::string& id);
std::string petHomes();                                 // for the app: your homes a pet can live in, [["id","label"],...]
bool ownsHome(const std::string& id);
std::string petHomeHere();  // that one, when a pet can live there (not on a lot, in a motel or at your tenants')
std::string homeHereId();                               // the home you're inside, "" if none
std::string firstOwnedHome();                           // "" if you own none
bool petPlace(const std::string& id, Vector3* at);      // where a pet lives in that home (the spot you come in at)
}

namespace phone { void touch(); }  // phone.cpp
namespace needs { void fun(int by); }  // needs.cpp
namespace pets {
struct PetSpot { Vector3 at; Entity e; int index; std::string label, tap, hold; };

namespace {
struct Kind { std::string cat, model, label; int price = 0; bool fights = false; uint64_t key = 0; int coats = 1; };
unsigned g_petNr = 0;
struct Pet {
    unsigned nr = ++g_petNr;  // this pet, wherever it is in the list and whatever it's called now: for what waits a while
    int kind = -1;
    std::string name, home;   // home: the id of the home it lives in ("" none)
    bool along = false;       // goes with you
    int coat = -1;            // which of its model's own looks (v1.21); -1 as the game makes it
    Ped e{};
    bool spawning = false;
    int fails = 0; double retryAt = 0;  // a model that won't come out: tried less and less often
    int task = 0;             // 1 follow, 2 wander, 3 fight, 4 trick, 5 in a car
    double taskAt = 0, trickUntil = 0;
    float bestD = 1e9f; double closerAt = 0;   // stuck check: the nearest it got, and when
    std::string trick; double trickCheck = 0;  // a scenario tried with "pets scenario", checked a moment later
    Entity target{}, car{};
};
std::vector<Kind> g_kinds;
std::vector<Pet> g_pets;
util::Ini g_ini;
bool g_loaded = false;
double g_next = 0;
constexpr int kMaxAlong = 3, kMaxPets = 24, kGroom = 120;  // a new coat at the groomer's
const char* const kHeNames[] = {"Max", "Rocky", "Duke", "Bruno", "Zeus", "Tank", "Diesel", "Ace", "Milo", "Oliver", "Simba", "Wilbur"};
const char* const kSheNames[] = {"Bella", "Luna", "Daisy", "Coco", "Roxy", "Lola", "Nala", "Sadie", "Cleo", "Kiki", "Dolly", "Rosie"};
const char* const kAnyNames[] = {"Kiwi", "Mango", "Peanut", "Biscuit", "Pickles", "Clover", "Sunny", "Ziggy", "Pepper", "Mochi", "Buddy", "Scout"};

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
Entity E(const engine::Handle& h) { Entity e; e.a = h.a, e.b = h.b; return e; }
std::wstring iniPath() { return worlds::dir() + L"pets.ini"; }

void loadKinds() {
    g_kinds.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"pets.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 5) continue;
        Kind k;
        k.cat = f[0], k.model = f[1], k.label = f[2], k.price = atoi(f[3].c_str()), k.fights = f[4] == "1", k.key = util::modelKey(f[1]);
        if (f.size() > 5) k.coats = std::max(1, atoi(f[5].c_str()));
        if (k.price > 0) g_kinds.push_back(k);
    }
    // The shop for the phone, written once: m model, n name, c category, p price, f fights, o coats
    std::string s = "[";
    for (size_t i = 0; i < g_kinds.size(); ++i)
        s += util::fmt("%s{\"m\":%s,\"n\":%s,\"c\":%s,\"p\":%d,\"f\":%d,\"o\":%d}", i ? "," : "", phone::js(g_kinds[i].model).c_str(), phone::js(g_kinds[i].label).c_str(),
                       phone::js(g_kinds[i].cat).c_str(), g_kinds[i].price, g_kinds[i].fights ? 1 : 0, g_kinds[i].coats);
    util::writeFile(util::dataDir() + L"phone\\pets.json", s + "]");
}
int kindOf(const std::string& model) {
    for (size_t i = 0; i < g_kinds.size(); ++i) if (g_kinds[i].model == model) return int(i);
    return -1;
}
void save() {
    if (!config::part(config::Pets)) return;  // (not read, so not written either)
    util::Ini n;
    n.seti("count", int(g_pets.size()));
    for (size_t i = 0; i < g_pets.size(); ++i) {
        const Pet& p = g_pets[i];
        n.set(util::fmt("pet.%zu", i), g_kinds[size_t(p.kind)].model + "|" + p.name + "|" + p.home + "|" + (p.along ? "1" : "0") + (p.coat >= 0 ? "|" + std::to_string(p.coat) : ""));
    }
    g_ini = n;
    g_ini.save(iniPath(), "Vice Living: your pets (Pets app). pet.N=model|name|home id|1 when it goes with you|its coat");
}
// Which animals are out, on disk: after a reload of the mods nobody knew them any more, and another Luna came beside the first
// (24 Dec 2026). Only good for this run of the game.
std::wstring noteFile() { return util::dataDir() + L"pets.on"; }
void note() {  // written when who's out changed
    static std::string last;
    std::string s;
    for (const Pet& p : g_pets) if (game::exists(p.e)) s += util::fmt("%llu %llu\n", (unsigned long long)p.e.a, (unsigned long long)p.e.b);
    if (s == last) return;
    last = s;
    if (s.empty()) { DeleteFileW(noteFile().c_str()); return; }
    if (FILE* f = _wfopen(noteFile().c_str(), L"wb")) fprintf(f, "%lu\n%s", GetCurrentProcessId(), s.c_str()), fclose(f);
}
void leftOver() {
    FILE* f = _wfopen(noteFile().c_str(), L"rb");
    if (!f) return;
    unsigned long run = 0;
    int gone = 0;
    if (fscanf(f, "%lu", &run) == 1 && run == GetCurrentProcessId()) {
        unsigned long long a = 0, b = 0;
        while (fscanf(f, "%llu %llu", &a, &b) == 2) {
            Ped e{};
            e.a = a, e.b = b;
            if (!game::exists(e) || e == game::me()) continue;
            const uint64_t m = game::modelOf(e);
            if (std::any_of(g_kinds.begin(), g_kinds.end(), [m](const Kind& k) { return k.key == m; })) gone += game::deleteEntity(e) ? 1 : 0;
        }
        util::log("pets: %d left over from before the reload sent off", gone);
    }
    fclose(f);
    DeleteFileW(noteFile().c_str());
}
void load() {
    g_loaded = true;
    loadKinds();
    leftOver();
    g_ini.load(iniPath());
    const int n = config::part(config::Pets) ? g_ini.geti("count", 0) : 0;
    for (int i = 0; i < n; ++i) {
        const std::vector<std::string> f = util::split(g_ini.get(util::fmt("pet.%d", i)), '|');
        if (f.size() < 4) continue;
        Pet p;
        p.kind = kindOf(f[0]), p.name = f[1], p.home = f[2], p.along = f[3] == "1";
        if (f.size() > 4) p.coat = atoi(f[4].c_str());
        if (p.kind >= 0) g_pets.push_back(p);
    }
    util::log("pets: %zu kinds for sale, %zu owned", g_kinds.size(), g_pets.size());
}
const Kind& kindFor(const Pet& p) { return g_kinds[size_t(p.kind)]; }
bool isDog(const Pet& p) { return kindFor(p).cat == "Dogs"; }
bool alive(const Ped& e) { return game::exists(e) && !ENTITY::IS_ENTITY_DEAD(e); }
int alongCount() { int n = 0; for (const Pet& p : g_pets) n += p.along ? 1 : 0; return n; }

std::string newName(const Kind& k) {
    // by the animal: "(Male)" / "Bull" / "Ram" ... a he; "(Female)" / "Cow" / "Hen" ... a she; else either
    const std::string& l = k.label;
    const bool he = l.find("(Male)") != std::string::npos || l.find("Bull") != std::string::npos || l.find("Ram") != std::string::npos ||
                    l.find("Billy") != std::string::npos || l.find("Rooster") != std::string::npos || l.find("Boar") != std::string::npos;
    const bool she = l.find("(Female)") != std::string::npos || l.find("Cow") != std::string::npos || l.find("Hen") != std::string::npos ||
                     l.find("Nanny") != std::string::npos || l.find("Ewe") != std::string::npos;
    const char* const* list = he ? kHeNames : she ? kSheNames : kAnyNames;
    const size_t n = he ? std::size(kHeNames) : she ? std::size(kSheNames) : std::size(kAnyNames);
    for (size_t t = 0; t < n; ++t) {
        const std::string c = list[(size_t(GetTickCount64()) + t) % n];
        if (std::none_of(g_pets.begin(), g_pets.end(), [&](const Pet& p) { return p.name == c; })) return c;
    }
    return util::fmt("%s %zu", list[0], g_pets.size() + 1);
}

// A name typed or spelled in the app: letters, digits, space, - and ', at most 16; "" if nothing's left.
std::string cleanName(const std::string& in) {
    std::string o;
    for (char c : in) {
        const unsigned char u = (unsigned char)c;
        if (isalnum(u) || c == ' ' || c == '-' || c == '\'') { if (!(c == ' ' && (o.empty() || o.back() == ' '))) o += c; }
        if (o.size() >= 16) break;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

// Somewhere on the ground beside you: a step behind, to the side for the second and third.
Vector3 besideYou(int slot) {
    const Ped me = game::me();
    // Indoors a step behind you can be through a wall (a glass one, at the first try): at your feet, then it steps aside
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me) || !homes::homeHereId().empty()) return game::coords(me);
    const float side = slot == 0 ? 0.f : slot == 1 ? 1.2f : -1.2f;
    Vector3 at = game::offset(me, side, -1.6f, 0.f);
    float z;
    if (game::groundZ(game::vec(at.x, at.y, at.z + 1.5f), &z) && std::fabs(z - at.z) < 3.f) at.z = z;
    return at;
}
int slotOf(int index) {
    int s = 0;
    for (int i = 0; i < index; ++i) s += g_pets[size_t(i)].along ? 1 : 0;
    return s;
}

void setUp(const Ped& e, bool fights) {
    const engine::Handle h = H(e);
    engine::entity::setInvincible(h, true);
    engine::entity::keep(h);
    engine::ped::ignoreEvents(h);  // no fleeing from shots and fights: it keeps our task
    engine::entity::shieldFrom(h, engine::ped::side(H(game::me())));  // your own stray shots
    // Animal tuning, as RDR2's flock tuning numbers it (the same numbers the open RDR2 dog companion mod by Shtivi
    // documents); GTA VI's animals run on the same system. Only when the game has the calls.
    if (game::nativeOk(0x05A68E78600E1FBDull)) {
        FLOCK::SET_ANIMAL_TUNING_BOOL_PARAM(e, 44, FALSE);  // ATB_StartFleeDecisionMakerDuringAlertedState: doesn't bolt when alarmed
        if (fights) FLOCK::SET_ANIMAL_TUNING_BOOL_PARAM(e, 32, TRUE);  // ATB_NeverRetreatFromMelee
    }
    if (fights && game::nativeOk(0x8688DBB03425DD37ull)) {
        FLOCK::SET_ANIMAL_TUNING_FLOAT_PARAM(e, 74, 1.f);  // ATF_ThreatResponseCombatProbability: fights rather than flees
        PED::SET_PED_CONFIG_FLAG(e, 154, TRUE);              // PCF_UseFollowLeaderThreatResponse: takes your threats as its own
    }
}

// A ped made inside a home isn't drawn until it's in the home's room: it goes into the room you're in (and is shown).
void intoYourRoom(const Ped& e) {
    const Ped me = game::me();
    const int in = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    if (in) INTERIOR::FORCE_ROOM_FOR_ENTITY(e, in, INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me));
    ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
}

Ped g_coatOn{};  // who is getting a coat now: not deleted in the middle of it
Pet* byNr(unsigned nr) { for (Pet& p : g_pets) if (p.nr == nr) return &p; return nullptr; }
bool putCoat(const Ped e, int coat) {  // worker fiber (its own copy of e: the pet can be given away meanwhile)
    std::string why;
    g_coatOn = e;
    parts::End done{[] { g_coatOn = Ped{}; }};
    untilBuilt(e);
    if (!game::exists(e)) return false;
    const looks::Result r = looks::wear(e, coat, &why);
    if (r != looks::Result::Done) util::log("pets: coat %d wouldn't go on: %s %s", coat, looks::text(r), why.c_str());
    untilBuilt(e);
    return r == looks::Result::Done;
}
void spawn(int i, Vector3 at, float heading) {
    Pet& p = g_pets[size_t(i)];
    p.spawning = true;
    const uint64_t key = kindFor(p).key;
    const std::string label = p.name;
    const unsigned nr = p.nr;
    // A pet from before there were coats keeps one of them from now on: it used to come in another each time.
    if (p.coat < 0 && kindFor(p).coats > 1) p.coat = int(GetTickCount64() / 97 % uint64_t(kindFor(p).coats)), save();
    // goes with the job, however that ends (done, stopped halfway, or no room for it in the queue): the next try may come
    const std::shared_ptr<void> making(nullptr, [nr](void*) { if (Pet* q = byNr(nr)) q->spawning = false; });
    jobs::post("pet", [nr, key, at, heading, label, making] {
        bool through = false;
        parts::End done{[&] {  // stopped halfway: not again at once
            if (Pet* q = through ? nullptr : byNr(nr)) ++q->fails, q->retryAt = util::now() + 30;
        }};
        Ped e{};
        std::string why;
        // the model first, so that making the animal doesn't have to wait for it
        game::loadModel(key, 6000);
        const bool ok = config::person(key, at, heading, &e, &why);
        const Pet* const now = byNr(nr);  // the coat it has by now: the groomer may have come first
        if (const int coat = now ? now->coat : -1; ok && coat >= 0) putCoat(e, coat);
        through = true;
        Pet* const it = byNr(nr);
        if (!it) { if (ok) untilBuilt(e), game::deleteEntity(e); return; }  // gone meanwhile
        Pet& q = *it;
        if (!ok) {
            ++q.fails;
            q.retryAt = util::now() + std::min(60.0, double(1 << std::min(q.fails, 6)));
            if (q.fails <= 3 || q.fails % 10 == 0) util::log("pets: %s didn't come (%s), %d tries", label.c_str(), why.c_str(), q.fails);
            return;
        }
        q.fails = 0;
        setUp(e, kindFor(q).fights);
        intoYourRoom(e);
        q.e = e, q.task = 0, q.taskAt = 0;
        util::log("pets: %s is here (%s)", label.c_str(), kindFor(q).model.c_str());
    });
}
void despawn(Pet& p) {
    sendAway(p.e, p.e == g_coatOn);
    p.e = Ped{}, p.task = 0;
}

// Who is fighting you or one of your pets now (nearest first), or none.
Entity threat(const Pet& p) {
    const engine::Handle me = H(game::me()), pet = H(p.e);
    for (const engine::Handle& o : engine::world::nearbyPeds(40.f, 16)) {
        if (!engine::ped::isHuman(o) || engine::ped::isDown(o) || engine::ped::isPlayer(o)) continue;
        if (engine::ped::inCombatWith(o, me) || engine::ped::inCombatWith(o, pet)) return E(o);
        // a fist fight isn't "combat" to the game: in a melee near you, and has hurt you or the pet
        if (PED::IS_PED_IN_MELEE_COMBAT(E(o)) && game::dist(game::coords(E(o)), game::coords(game::me())) < 4.f &&
            (engine::entity::damagedBy(me, o) || engine::entity::damagedBy(pet, o)))
            return E(o);
    }
    return Entity{};
}
// A ped with a gun doesn't fight a pet (only fists and melee are turned on a pet). This game build faults on
// GET_CURRENT_TARGET_FOR_PED, so it goes by who is in combat with whom: an armed ped fighting a pet is turned on you if
// it's fighting you too, else made to stop.
void noGunsOnPets() {
    const engine::Handle me = H(game::me());
    for (const engine::Handle& o : engine::world::nearbyPeds(60.f, 16)) {
        if (!engine::ped::isHuman(o) || engine::ped::isPlayer(o) || engine::ped::isDown(o)) continue;
        for (const Pet& p : g_pets) {
            if (!alive(p.e) || !engine::ped::inCombatWith(o, H(p.e))) continue;
            if (!engine::weapon::isGun(engine::weapon::held(o))) continue;
            if (engine::ped::inCombatWith(o, me)) engine::ped::fight(o, me);
            else engine::ped::clearTasks(o, false);
            util::log("pets: a ped with a gun was turned away from %s", p.name.c_str());
            break;
        }
    }
}
void withYou(int i, double now) {
    Pet& p = g_pets[size_t(i)];
    const Ped me = game::me();
    const Vehicle car = game::vehicle();
    const engine::Handle pe = H(p.e);
    if (now < p.trickUntil) return;
    if (car.valid()) {  // ride along
        if (p.task == 5 && p.car == car) return;
        if (now - p.taskAt < 1.0) return;
        p.taskAt = now;
        // This game won't seat an animal (SET_PED_INTO_VEHICLE leaves it standing, every seat, 2026-12-20): it rides along
        // out of sight instead, fixed to the car, and gets out beside you
        if (p.task == 5) ENTITY::DETACH_ENTITY(p.e, FALSE, FALSE);  // a different car now
        engine::ped::clearTasks(pe, true);
        ENTITY::SET_ENTITY_VISIBLE(p.e, FALSE);
        ENTITY::SET_ENTITY_COLLISION(p.e, FALSE, FALSE, FALSE);
        ENTITY::ATTACH_ENTITY_TO_ENTITY(p.e, car, 0, game::vec(0.f, 0.f, 0.3f), game::vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
        p.task = 5, p.car = car;
        util::log("pets: %s rides along", p.name.c_str());
        return;
    }
    if (p.task == 5) {  // you got out: it gets out beside you
        ENTITY::DETACH_ENTITY(p.e, FALSE, FALSE);
        ENTITY::SET_ENTITY_COLLISION(p.e, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(p.e, TRUE);
        game::teleport(p.e, besideYou(slotOf(i)));
        intoYourRoom(p.e);
        p.task = 0, p.car = Entity{}, p.bestD = 1e9f, p.closerAt = now;
        util::log("pets: %s got out with you", p.name.c_str());
    }
    const Vector3 pc = game::coords(p.e), mc = game::coords(me);
    const float d = game::dist(pc, mc);
    // Stuck (on a roof or awning, behind a fence, a storey off): no closer for 5 s while more than 6 m off, or 3 m above
    // or below you while more than 4 m off
    if (d < p.bestD - 0.5f || d < 6.f) p.bestD = d, p.closerAt = now;
    const bool stuck = (d > 6.f && now - p.closerAt > 5.0) || (d > 4.f && std::fabs(pc.z - mc.z) > 3.f && now - p.closerAt > 2.0);
    if (d > 35.f || stuck) {  // fell behind, you went somewhere, or it can't get to you: brought back
        if (stuck) util::log("pets: %s was stuck %.1f m off (%.1f m up): brought to you", p.name.c_str(), d, pc.z - mc.z);
        game::teleport(p.e, besideYou(slotOf(i))); intoYourRoom(p.e);
        p.task = 0, p.bestD = 1e9f, p.closerAt = now;
        return;
    }
    if (kindFor(p).fights) {
        const Entity foe = threat(p);
        if (foe.valid() && game::dist(game::coords(foe), mc) < 30.f) {
            p.closerAt = now;  // chasing someone isn't being stuck
            if (p.task != 3 || p.target != foe || now - p.taskAt > 6.0) {
                engine::ped::fight(pe, H(foe));
                p.task = 3, p.target = foe, p.taskAt = now;
            }
            return;
        }
    }
    if (p.task != 1 || now - p.taskAt > 8.0 || (d > 6.f && engine::entity::speed(pe) < 0.2f && now - p.taskAt > 2.0)) {
        const int s = slotOf(i);
        engine::ped::follow(pe, H(me), engine::Vec3{s == 0 ? 0.f : s == 1 ? 1.2f : -1.2f, -1.4f, 0.f}, d > 8.f ? 3.f : 2.f);
        p.task = 1, p.target = Entity{}, p.taskAt = now;
    }
}
void atHome(Pet& p, const Vector3& place, double now) {
    if (now < p.trickUntil) return;
    const float d = game::dist(game::coords(p.e), place);
    if (d > 12.f) { game::teleport(p.e, place); p.task = 0; }
    if (p.task != 2 || now - p.taskAt > 30.0) {
        TASK::TASK_WANDER_IN_AREA(p.e, place, 4.f, 2.f, 6.f, FALSE);
        p.task = 2, p.taskAt = now;
    }
}

// (v1.23) Petting it, seen: the game's own clips for the two of you (three of them for a small, a middling and a big dog, and for a cat).
// Birds and rabbits have none. dist: how far in front of you it stands; turn: the way it faces, from facing you (degrees). Tests: pets pat.
struct Pat { std::string dict; float dist = 0.75f, turn = 0; };
bool patFor(const Pet& p, Pat* out) {
    const Kind& k = kindFor(p);
    const std::string who = game::lead() == 0 ? "female" : "male";
    if (k.cat == "Cats") { *out = Pat{"gameplay@creatures@land@mammal@cat@interaction@" + who + "@pat", 0.6f, 0}; return true; }
    if (k.cat != "Dogs") return false;
    const auto has = [&](std::initializer_list<const char*> l) { for (const char* s : l) if (k.model.find(s) != std::string::npos) return true; return false; };
    const char* size = has({"chihuahua", "maltese", "yorkshire", "bulldogfrench"}) ? "small" : has({"rottweiler", "doberman", "shepherdgerman", "malinois"}) ? "x-large" : "medium";
    *out = Pat{std::string("gameplay@creatures@land@mammal@dog@") + size + "@interaction@" + who + "@pat", size[0] == 's' ? 0.6f : 0.85f, 0};
    return true;
}
bool pat(int i, float dist, float turn, int which) {
    Pet& p = g_pets[size_t(i)];
    Pat how;
    if (!patFor(p, &how) || game::vehicle().valid() || p.trickUntil > util::now()) return false;
    if (dist > 0) how.dist = dist, how.turn = turn;
    static int s_next = 0;
    const int n = which > 0 ? which : s_next++ % 3 + 1;
    const unsigned nr = p.nr;
    p.trickUntil = util::now() + 12.0, p.task = 4;
    return jobs::post("pet it", [nr, how, n, mark = parts::held(clips::two)] {
        const auto find = [nr]() -> Pet* { for (Pet& q : g_pets) if (q.nr == nr && alive(q.e)) return &q; return nullptr; };
        Pet* q = find();
        if (!q) return;
        const Ped me = game::me(), it = q->e;
        const std::string mine = util::fmt("pat_%02d", n), its = mine + "_animal";
        if (!clips::load(how.dict.c_str(), 2500)) { if ((q = find())) q->trickUntil = 0; util::log("pets: %s didn't load", how.dict.c_str()); return; }
        if (!(q = find()) || !(q->e == it) || !(me == game::me()) || game::dist(game::coords(me), game::coords(it)) > 4.f) {  // gone, given away or off meanwhile
            if (q) q->trickUntil = 0;
            clips::drop(how.dict.c_str());
            return;
        }
        const Vector3 a = game::coords(me), b = game::coords(it);
        const float hd = std::atan2(-(b.x - a.x), b.y - a.y);
        ENTITY::SET_ENTITY_HEADING(me, hd);
        TASK::CLEAR_PED_TASKS(it, FALSE, FALSE);
        const Vector3 there = game::vec(a.x - std::sin(hd) * how.dist, a.y + std::cos(hd) * how.dist, b.z);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(it, there, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(it, hd + 3.14159f + how.turn * 0.01745329f);
        WAIT(50);
        const clips::How h;
        clips::play(me, how.dict.c_str(), mine.c_str(), h), clips::play(it, how.dict.c_str(), its.c_str(), h);
        WAIT(400);
        const bool mineOn = clips::playing(me, how.dict.c_str(), mine.c_str()), itsOn = clips::playing(it, how.dict.c_str(), its.c_str());
        const double t0 = util::now();
        while (util::now() - t0 < 7.0 && game::exists(it) && clips::playing(me, how.dict.c_str(), mine.c_str())) WAIT(100);
        util::log("pets: petting %s: %s %s: you %s, it %s, %.1f s", (q = find()) ? q->name.c_str() : "?", how.dict.c_str(), mine.c_str(), mineOn ? "on" : "NOT on", itsOn ? "on" : "NOT on", util::now() - t0 + 0.4);
        if (game::exists(it)) clips::stop(it, how.dict.c_str(), its.c_str(), 0.3f);
        clips::drop(how.dict.c_str());
        if ((q = find())) q->trickUntil = 0;
    });
}
void use(int i, bool hold, double now) {
    if (i < 0 || i >= int(g_pets.size())) return;
    Pet& p = g_pets[size_t(i)];
    if (!alive(p.e)) return;
    if (hold) {
        if (p.along) {
            if (p.home.empty() || !homes::ownsHome(p.home)) return util::notify("%s has no home to go to: buy a home, and %s lives there", p.name.c_str(), p.name.c_str());
            p.along = false;
            despawn(p);
            save();
            return util::notify("%s went home to %s", p.name.c_str(), homes::homeLabel(p.home).c_str());
        }
        if (alongCount() >= kMaxAlong) return util::notify("Three pets are with you already: send one home first");
        p.along = true, p.task = 0;
        save();
        return util::notify("%s comes with you", p.name.c_str());
    }
    // Pet it. A dog: RDR2's patting interaction (TASK_ANIMAL_INTERACTION with "Interaction_Dog_Patting", as the open
    // RDR2 dog companion mod by Shtivi uses it) when this game has that native; else you both turn to each other and a
    // dog barks back.
    if (Pat x; p.trickUntil > now + 3.0 && patFor(p, &x)) return;  // at it already
    if (pat(i, 0, 0, 0)) {
        util::notify("You pet %s", p.name.c_str());
        needs::fun(10);
        return;
    }
    const Ped me = game::me();
    constexpr uint64_t kAnimalInteraction = 0xCD181A959CFDD7F4ull;  // RDR2's TASK_ANIMAL_INTERACTION
    if (isDog(p) && game::nativeOk(kAnimalInteraction)) {
        vh::invoke<void>(kAnimalInteraction, me, p.e, util::joaat("Interaction_Dog_Patting"), 0, 0);
        util::log("pets: patting %s (TASK_ANIMAL_INTERACTION)", p.name.c_str());
    } else {
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(me, p.e, 1200, 0.f, 0.f, 0.f);
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(p.e, me, 1500, 0.f, 0.f, 0.f);
        if (isDog(p)) TASK::TASK_BARK(p.e, me, FALSE);
    }
    p.trickUntil = now + 2.5, p.task = 4;
    util::notify("You pet %s", p.name.c_str());
    needs::fun(10);
}

void buy(int k, const std::string& named, int coat) {
    jobs::post("buy pet", [k, named, coat] {
        const Kind kind = g_kinds[size_t(k)];
        if (int(g_pets.size()) >= kMaxPets) return util::notify("You have %d pets: that's the most", kMaxPets);
        std::string how;
        if (!homes::payFor(kind.price, &how)) return util::notify("%s", how.c_str());
        Pet p;
        p.kind = k, p.name = named.empty() ? newName(kind) : named;
        if (coat >= 0 && coat < kind.coats) p.coat = coat;
        p.home = homes::petHomeHere();
        if (p.home.empty()) p.home = homes::firstOwnedHome();
        p.along = alongCount() < kMaxAlong || p.home.empty();
        g_pets.push_back(p);
        save();
        util::log("pets: bought %s (%s) for %d, home %s", p.name.c_str(), kind.model.c_str(), kind.price, p.home.c_str());
        career::did("pet");
        if (p.along) util::notify("%s the %s is yours (%s, %s): here they come", p.name.c_str(), kind.label.c_str(), homes::moneyText(kind.price).c_str(), how.c_str());
        else util::notify("%s the %s is yours (%s, %s): waiting at %s", p.name.c_str(), kind.label.c_str(), homes::moneyText(kind.price).c_str(), how.c_str(),
                          homes::homeLabel(p.home).c_str());
    });
}
void remove(int i) {
    Pet& p = g_pets[size_t(i)];
    despawn(p);
    util::notify("%s went to a new family", p.name.c_str());
    g_pets.erase(g_pets.begin() + i);
    save();
}
}  // namespace

void tick(double now) {
    if (!g_loaded) load();
    if (!config::part(config::Pets)) return;
    if (now < g_next) return;
    g_next = now + 0.5;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const std::string here = homes::homeHereId();
    for (int i = 0; i < int(g_pets.size()); ++i) {
        Pet& p = g_pets[size_t(i)];
        const bool homesOn = config::part(config::Homes);  // (v1.30) switched off, no home is yours: theirs are kept
        if (homesOn && p.home.empty() && !homes::firstOwnedHome().empty()) {  // bought before you had a home: lives in your first
            p.home = homes::firstOwnedHome();
            save();
        }
        if (homesOn && !p.home.empty() && !homes::ownsHome(p.home)) {  // its home was sold
            p.home = homes::firstOwnedHome();
            if (p.home.empty() && !p.along) p.along = true;
            save();
        }
        Vector3 place{};
        const bool home = !p.along && !p.home.empty() && p.home == here && homes::petPlace(p.home, &place);
        if (!p.along && !home) { if (game::exists(p.e)) despawn(p); continue; }
        if (p.spawning || now < p.retryAt) continue;
        if (!alive(p.e)) {
            if (!parts::settled()) continue;  // not into the loading
            if (game::exists(p.e)) game::deleteEntity(p.e);
            if (p.along) spawn(i, besideYou(slotOf(i)), game::heading(me));
            else spawn(i, place, 0.f);
            continue;
        }
        // never hurt for long: SET_ENTITY_INVINCIBLE alone let a punch take health off (116 -> 96, 2026-12-20)
        { const engine::Handle h = H(p.e); const int mx = engine::entity::maxHealth(h); if (mx > 0 && engine::entity::health(h) < mx) engine::entity::setHealth(h, mx); }
        if (p.along) withYou(i, now);
        else atHome(p, place, now);
    }
    note();
    noGunsOnPets();
    for (Pet& p : g_pets)  // a scenario tried with "pets scenario": did the game take it?
        if (!p.trick.empty() && now > p.trickCheck) {
            if (alive(p.e)) util::log("pets: scenario %s on %s: %s", p.trick.c_str(), p.name.c_str(),
                                      PED::IS_PED_USING_SCENARIO_HASH(p.e, util::joaat(p.trick.c_str())) ? "running" : "not running");
            p.trick.clear();
        }
}

bool isPet(const Entity& e) {  // homes.cpp leaves these be when it clears people out of a home
    for (const Pet& p : g_pets) if (game::exists(p.e) && p.e == e) return true;
    if (game::exists(g_coatOn) && g_coatOn == e) return true;
    // one that's only just being made isn't on the list yet
    const uint64_t m = game::modelOf(e);
    return std::any_of(g_pets.begin(), g_pets.end(), [m](const Pet& p) { return p.spawning && kindFor(p).key == m; });
}
// Spots for homes.cpp's look-and-press E: each pet of yours that's out.
std::vector<PetSpot> spots() {
    std::vector<PetSpot> v;
    for (int i = 0; i < int(g_pets.size()); ++i) {
        const Pet& p = g_pets[size_t(i)];
        if (!alive(p.e) || p.task == 5) continue;
        PetSpot s;
        s.at = game::coords(p.e), s.e = p.e, s.index = i, s.label = p.name, s.tap = "Pet " + p.name;
        s.hold = p.along ? (p.home.empty() ? "" : "Send " + p.name + " home") : "Take " + p.name + " with you";
        v.push_back(s);
    }
    return v;
}
void useSpot(int index, bool hold) { use(index, hold, util::now()); }

std::string phoneJson() {
    if (!g_loaded) load();
    std::string s = "\"pets\":[";
    for (size_t i = 0; i < g_pets.size(); ++i) {
        const Pet& p = g_pets[i];
        s += util::fmt("%s{\"i\":%zu,\"n\":%s,\"m\":%s,\"k\":%s,\"h\":%s,\"a\":%d,\"f\":%d,\"o\":%d}", i ? "," : "", i, phone::js(p.name).c_str(), phone::js(kindFor(p).model).c_str(),
                       phone::js(kindFor(p).label).c_str(), phone::js(p.home.empty() ? "" : homes::homeLabel(p.home)).c_str(), p.along ? 1 : 0, kindFor(p).fights ? 1 : 0, p.coat);
    }
    return s + "],\"petHomes\":" + homes::petHomes();
}
// The Pets app: buy MODEL; along N, home N, rename N, rehome N (gives it away)
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    if (act == "buy") {  // id: MODEL, or MODEL:NAME:COAT with what was chosen in the app
        const size_t c = id.find(':');
        const int k = kindOf(id.substr(0, c));
        const size_t c2 = c == std::string::npos ? c : id.find(':', c + 1);
        const std::string named = c == std::string::npos ? "" : cleanName(id.substr(c + 1, c2 == std::string::npos ? c2 : c2 - c - 1));
        const int coat = c2 == std::string::npos || c2 + 1 >= id.size() ? -1 : atoi(id.c_str() + c2 + 1);
        if (k < 0) return "That animal isn't in the shop";
        if (int(g_pets.size()) >= kMaxPets) return util::fmt("You have %d pets: that's the most", kMaxPets);
        const std::string no = homes::cantAfford(g_kinds[size_t(k)].price);
        if (!no.empty()) return no;
        buy(k, named, coat);
        return "Buying a " + g_kinds[size_t(k)].label + (named.empty() ? "" : " called " + named);
    }
    const int i = atoi(id.c_str());
    if (i < 0 || i >= int(g_pets.size())) return "That pet isn't yours";
    Pet& p = g_pets[size_t(i)];
    if (act == "along") {
        if (p.along) return p.name + " is with you";
        if (alongCount() >= kMaxAlong) return "Three pets are with you already: send one home first";
        p.along = true, p.task = 0;
        despawn(p);  // comes to you, wherever it was
        save();
        return p.name + " is on the way to you";
    }
    if (act == "home") {
        if (!p.along) return p.name + " is at home";
        if (p.home.empty() || !homes::ownsHome(p.home)) return p.name + " has no home to go to: buy a home first";
        p.along = false;
        despawn(p);
        save();
        return p.name + " went home to " + homes::homeLabel(p.home);
    }
    if (act == "rename") {  // id: N:NAME, or N for a name picked for you
        const size_t c = id.find(':');
        const std::string named = c == std::string::npos ? "" : cleanName(id.substr(c + 1));
        p.name = named.empty() ? newName(kindFor(p)) : named;
        save();
        return "Now called " + p.name;
    }
    if (act == "coat") {  // id: N:COAT, at the groomer's (v1.21)
        const size_t c = id.find(':');
        const int coat = c == std::string::npos ? -1 : atoi(id.c_str() + c + 1);
        if (coat < 0 || coat >= kindFor(p).coats) return "No such coat";
        if (coat == p.coat) return p.name + " has that coat";
        const std::string no = homes::cantAfford(kGroom);
        if (!no.empty()) return no;
        const bool posted = jobs::post("groomer", [nr = p.nr, coat] {
            std::string how;
            const Pet* const was = byNr(nr);
            if (!was || was->coat == coat) return;  // asked twice before the first was done: paid once
            if (!homes::payFor(kGroom, &how)) return util::notify("%s", how.c_str());
            Pet* const q = byNr(nr);
            if (!q) return homes::refundTo(kGroom);  // given away while the bank answered
            q->coat = coat;
            const std::string name = q->name;
            const Ped e = q->e;
            save();
            phone::touch();
            if (alive(e)) putCoat(e, coat);
            util::log("pets: %s has coat %d", name.c_str(), coat);
            util::notify("%s is back from the groomer (%s, %s)", name.c_str(), homes::moneyText(kGroom).c_str(), how.c_str());
        });
        return posted ? "Taking " + p.name + " to the groomer" : "The groomer is busy: try again in a moment";
    }
    if (act == "moveto") {  // id: N:HOME ID, from anywhere (v1.21)
        const size_t c = id.find(':');
        const std::string to = c == std::string::npos ? "" : id.substr(c + 1);
        if (to.empty() || !homes::ownsHome(to)) return "That home isn't yours";
        p.home = to;
        if (!p.along) despawn(p);  // it's at the new place now
        save();
        return p.name + " lives at " + homes::homeLabel(to) + " now";
    }
    if (act == "movehere") {
        const std::string here = homes::petHomeHere();
        if (here.empty()) return "Go inside one of your homes first";
        p.home = here;
        save();
        return p.name + " lives at " + homes::homeLabel(here) + " now";
    }
    if (act == "rehome") { const std::string n = p.name; remove(i); return n + " went to a new family"; }
    return "Unknown request";
}

// The photo studio's list (phone.cpp)
int coatsOf(int i) { return i >= 0 && i < int(g_kinds.size()) ? g_kinds[size_t(i)].coats : 1; }
bool coatOn(const Ped& e, int coat) { return putCoat(e, coat); }
int kindCount() { if (!g_loaded) load(); return int(g_kinds.size()); }
bool kindAt(int i, std::string* model, uint64_t* key, std::string* cat) {
    if (!g_loaded) load();
    if (i < 0 || i >= int(g_kinds.size())) return false;
    *model = g_kinds[size_t(i)].model, *key = g_kinds[size_t(i)].key, *cat = g_kinds[size_t(i)].cat;
    return true;
}

// Dev commands (ViceLiving\command.txt "pets ..."): list | buy MODEL | along N | home N | use N [hold] | out | scenario N NAME
std::string lab(const std::string& sub, const std::string& arg) {
    if (!g_loaded) load();
    if (sub == "list" || sub.empty()) {
        std::string s = util::fmt("%zu kinds, %zu owned:", g_kinds.size(), g_pets.size());
        for (size_t i = 0; i < g_pets.size(); ++i) {
            const Pet& p = g_pets[i];
            s += util::fmt(" [%zu %s %s %s %s task %d%s]", i, p.name.c_str(), kindFor(p).model.c_str(), p.along ? "along" : "home", p.home.c_str(), p.task,
                           alive(p.e) ? util::fmt(" at %.1f m", game::dist(game::coords(p.e), game::coords(game::me()))).c_str() : " not out");
        }
        return s;
    }
    if (sub == "buy" || sub == "coat" || sub == "moveto") return phoneAct(sub, arg);
    if (sub == "coats") {  // how many looks each kind has, into pets-coats.txt (tools\pets_data.py puts them in the shop's list)
        jobs::post("pets coats", [] {
            std::string out;
            for (const Kind& k : g_kinds) {
                Ped e{};
                std::string why;
                if (!vspawn::ped(k.key, game::offset(game::me(), 0.f, 4.f, 0.f), 0.f, &e, &why)) { util::log("pets: %s didn't come (%s)", k.model.c_str(), why.c_str()); continue; }
                WAIT(250);
                const int n = looks::count(e, &why);
                out += k.model + "|" + std::to_string(n) + "\n";
                util::log("pets: %s has %d coats %s", k.model.c_str(), n, why.c_str());
                game::deleteEntity(e);
                WAIT(100);
            }
            util::writeFile(util::dataDir() + L"pets-coats.txt", out);
            util::log("pets: coats counted");
        });
        return "counting";
    }
    if (sub == "rename") {  // rename N [NAME]
        const size_t sp = arg.find(' ');
        return phoneAct("rename", sp == std::string::npos ? arg : arg.substr(0, sp) + ":" + arg.substr(sp + 1));
    }
    if (sub == "along" || sub == "home" || sub == "rehome" || sub == "movehere") return phoneAct(sub, arg);
    if (sub == "use") {
        const std::vector<std::string> w = util::split(arg, ' ');
        use(atoi(w.empty() ? "0" : w[0].c_str()), w.size() > 1 && w[1] == "hold", util::now());
        return "used";
    }
    if (sub == "out") {  // which pets are out, and their state
        std::string s;
        for (const Pet& p : g_pets)
            if (alive(p.e))
                s += util::fmt("%s: inv %d car %d health %d visible %d interior %d/%d room %08X/%08X; ", p.name.c_str(), ENTITY::GET_ENTITY_CAN_BE_DAMAGED(p.e) ? 0 : 1,
                               engine::ped::inAnyVehicle(H(p.e)) ? 1 : 0, engine::entity::health(H(p.e)), ENTITY::IS_ENTITY_VISIBLE(p.e) ? 1 : 0,
                               INTERIOR::GET_INTERIOR_FROM_ENTITY(p.e), INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()), INTERIOR::GET_ROOM_KEY_FROM_ENTITY(p.e),
                               INTERIOR::GET_ROOM_KEY_FROM_ENTITY(game::me()));
        return s.empty() ? "none out" : s;
    }
    if (sub == "foe") {  // foe [gun]: a stranger 5 m ahead who goes for you (fists, or the Gunslinger set): tests your pets' fighting
        const bool gun = arg == "gun";
        const Vector3 at = game::offset(game::me(), 0.f, 5.f, 0.f);
        jobs::post("pets foe", [at, gun] {
            Ped e{};
            std::string why;
            if (!vspawn::ped(util::modelKey("a_m_y_aa_genpop_casual_mixed_mid_00"), at, game::heading(game::me()) + 3.14159265f, &e, &why))
                return util::log("pets: foe didn't come (%s)", why.c_str());
            engine::entity::keep(H(e));
            if (gun) game::giveWeaponSet(e, 1);
            engine::ped::fight(H(e), H(game::me()));
            util::log("pets: a foe (%s) goes for you", gun ? "with a gun" : "with fists");
        });
        return "foe coming";
    }
    if (sub == "pat") {  // pat N DIST TURN WHICH: pet it from there (to find how far apart the clips want you)
        int n = 0, which = 0; float dist = 0, turn = 0;
        if (sscanf(arg.c_str(), "%d %f %f %d", &n, &dist, &turn, &which) < 1 || n < 0 || n >= int(g_pets.size()) || !alive(g_pets[size_t(n)].e)) return "pat N DIST TURN WHICH, for a pet that's out";
        return pat(n, dist, turn, which) ? "petting it" : "no";
    }
    if (sub == "scenario") {  // scenario N NAME: try a scenario on a pet (to find sit / lie down for each kind)
        const size_t sp = arg.find(' ');
        const int i = atoi(arg.c_str());
        if (sp == std::string::npos || i < 0 || i >= int(g_pets.size()) || !alive(g_pets[size_t(i)].e)) return "scenario N NAME (a pet that's out)";
        Pet& p = g_pets[size_t(i)];
        const std::string name = arg.substr(sp + 1);
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p.e, util::joaat(name.c_str()), -1, TRUE, 0, -1.f, FALSE);
        p.trickUntil = util::now() + 8.0, p.task = 4;
        p.trick = name, p.trickCheck = util::now() + 1.5;
        return name;
    }
    return "pets list | buy MODEL | along N | home N | rename N | rehome N | movehere N | use N [hold] | out | scenario N NAME";
}
}  // namespace pets
