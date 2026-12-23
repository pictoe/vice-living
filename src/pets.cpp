// Vice Living - Pets (2026-12-20): animals you buy in the Pets phone app. The shop is ViceLiving\pets.txt
// (category|model|label|price|fights; made by character-creator\tools\pets_data.py from the game's own animal models).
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
#include "kerosene.h"
#include "engine.h"

#include <algorithm>
#include <cmath>

namespace homes {  // homes.cpp
bool payFor(int64_t price, std::string* how);
std::string cantAfford(int64_t price);
void refundTo(int64_t amount);
std::string moneyText(int64_t v);
std::string homeLabel(const std::string& id);
bool ownsHome(const std::string& id);
std::string homeHereId();                               // the home you're inside, "" if none
std::string firstOwnedHome();                           // "" if you own none
bool petPlace(const std::string& id, Vector3* at);      // where a pet lives in that home (the spot you come in at)
}

namespace needs { void fun(int by); }  // needs.cpp
namespace pets {
struct PetSpot { Vector3 at; Entity e; int index; std::string label, tap, hold; };

namespace {
struct Kind { std::string cat, model, label; int price = 0; bool fights = false; uint64_t key = 0; };
struct Pet {
    int kind = -1;
    std::string name, home;   // home: the id of the home it lives in ("" none)
    bool along = false;       // goes with you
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
constexpr int kMaxAlong = 3, kMaxPets = 24;
const char* const kHeNames[] = {"Max", "Rocky", "Duke", "Bruno", "Zeus", "Tank", "Diesel", "Ace", "Milo", "Oliver", "Simba", "Wilbur"};
const char* const kSheNames[] = {"Bella", "Luna", "Daisy", "Coco", "Roxy", "Lola", "Nala", "Sadie", "Cleo", "Kiki", "Dolly", "Rosie"};
const char* const kAnyNames[] = {"Kiwi", "Mango", "Peanut", "Biscuit", "Pickles", "Clover", "Sunny", "Ziggy", "Pepper", "Mochi", "Buddy", "Scout"};

engine::Handle H(const Entity& e) { return engine::Handle{e.a, e.b}; }
Entity E(const engine::Handle& h) { Entity e; e.a = h.a, e.b = h.b; return e; }
std::wstring iniPath() { return util::dataDir() + L"pets.ini"; }

void loadKinds() {
    g_kinds.clear();
    for (const std::string& raw : util::readLines(util::dataDir() + L"pets.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 5) continue;
        Kind k;
        k.cat = f[0], k.model = f[1], k.label = f[2], k.price = atoi(f[3].c_str()), k.fights = f[4] == "1", k.key = util::modelKey(f[1]);
        if (k.price > 0) g_kinds.push_back(k);
    }
    // The shop for the phone, written once: m model, n name, c category, p price, f fights
    std::string s = "[";
    for (size_t i = 0; i < g_kinds.size(); ++i)
        s += util::fmt("%s{\"m\":%s,\"n\":%s,\"c\":%s,\"p\":%d,\"f\":%d}", i ? "," : "", phone::js(g_kinds[i].model).c_str(), phone::js(g_kinds[i].label).c_str(),
                       phone::js(g_kinds[i].cat).c_str(), g_kinds[i].price, g_kinds[i].fights ? 1 : 0);
    util::writeFile(util::dataDir() + L"phone\\pets.json", s + "]");
}
int kindOf(const std::string& model) {
    for (size_t i = 0; i < g_kinds.size(); ++i) if (g_kinds[i].model == model) return int(i);
    return -1;
}
void save() {
    util::Ini n;
    n.seti("count", int(g_pets.size()));
    for (size_t i = 0; i < g_pets.size(); ++i) {
        const Pet& p = g_pets[i];
        n.set(util::fmt("pet.%zu", i), g_kinds[size_t(p.kind)].model + "|" + p.name + "|" + p.home + "|" + (p.along ? "1" : "0"));
    }
    g_ini = n;
    g_ini.save(iniPath(), "Vice Living: your pets (Pets app). pet.N=model|name|home id|1 when it goes with you");
}
void load() {
    g_loaded = true;
    loadKinds();
    g_ini.load(iniPath());
    const int n = g_ini.geti("count", 0);
    for (int i = 0; i < n; ++i) {
        const std::vector<std::string> f = util::split(g_ini.get(util::fmt("pet.%d", i)), '|');
        if (f.size() < 4) continue;
        Pet p;
        p.kind = kindOf(f[0]), p.name = f[1], p.home = f[2], p.along = f[3] == "1";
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

void spawn(int i, Vector3 at, float heading) {
    Pet& p = g_pets[size_t(i)];
    p.spawning = true;
    const uint64_t key = kindFor(p).key;
    const std::string label = p.name;
    jobs::post("pet", [i, key, at, heading, label] {
        Ped e{};
        std::string why;
        const bool ok = vspawn::ped(key, at, heading, &e, &why);
        if (i >= int(g_pets.size()) || g_pets[size_t(i)].name != label) { if (ok) game::deleteEntity(e); return; }  // gone meanwhile
        Pet& q = g_pets[size_t(i)];
        q.spawning = false;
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
    if (game::exists(p.e)) game::deleteEntity(p.e);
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

void buy(int k, const std::string& named) {
    jobs::post("buy pet", [k, named] {
        const Kind kind = g_kinds[size_t(k)];
        if (int(g_pets.size()) >= kMaxPets) return util::notify("You have %d pets: that's the most", kMaxPets);
        std::string how;
        if (!homes::payFor(kind.price, &how)) return util::notify("%s", how.c_str());
        Pet p;
        p.kind = k, p.name = named.empty() ? newName(kind) : named;
        p.home = homes::homeHereId();
        if (p.home.empty()) p.home = homes::firstOwnedHome();
        p.along = alongCount() < kMaxAlong || p.home.empty();
        g_pets.push_back(p);
        save();
        util::log("pets: bought %s (%s) for %d, home %s", p.name.c_str(), kind.model.c_str(), kind.price, p.home.c_str());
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
    if (now < g_next) return;
    g_next = now + 0.5;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const std::string here = homes::homeHereId();
    for (int i = 0; i < int(g_pets.size()); ++i) {
        Pet& p = g_pets[size_t(i)];
        if (p.home.empty() && !homes::firstOwnedHome().empty()) {  // bought before you had a home: lives in your first
            p.home = homes::firstOwnedHome();
            save();
        }
        if (!p.home.empty() && !homes::ownsHome(p.home)) {  // its home was sold
            p.home = homes::firstOwnedHome();
            if (p.home.empty() && !p.along) p.along = true;
            save();
        }
        Vector3 place{};
        const bool home = !p.along && !p.home.empty() && p.home == here && homes::petPlace(p.home, &place);
        if (!p.along && !home) { if (game::exists(p.e)) despawn(p); continue; }
        if (p.spawning || now < p.retryAt) continue;
        if (!alive(p.e)) {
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
    return false;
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
        s += util::fmt("%s{\"i\":%zu,\"n\":%s,\"m\":%s,\"k\":%s,\"h\":%s,\"a\":%d,\"f\":%d}", i ? "," : "", i, phone::js(p.name).c_str(), phone::js(kindFor(p).model).c_str(),
                       phone::js(kindFor(p).label).c_str(), phone::js(p.home.empty() ? "" : homes::homeLabel(p.home)).c_str(), p.along ? 1 : 0, kindFor(p).fights ? 1 : 0);
    }
    return s + "]";
}
// The Pets app: buy MODEL; along N, home N, rename N, rehome N (gives it away)
std::string phoneAct(const std::string& act, const std::string& id) {
    if (!g_loaded) load();
    if (act == "buy") {  // id: MODEL, or MODEL:NAME with the name chosen in the app
        const size_t c = id.find(':');
        const int k = kindOf(id.substr(0, c));
        const std::string named = c == std::string::npos ? "" : cleanName(id.substr(c + 1));
        if (k < 0) return "That animal isn't in the shop";
        if (int(g_pets.size()) >= kMaxPets) return util::fmt("You have %d pets: that's the most", kMaxPets);
        const std::string no = homes::cantAfford(g_kinds[size_t(k)].price);
        if (!no.empty()) return no;
        buy(k, named);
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
    if (act == "movehere") {
        const std::string here = homes::homeHereId();
        if (here.empty()) return "Go inside one of your homes first";
        p.home = here;
        save();
        return p.name + " lives at " + homes::homeLabel(here) + " now";
    }
    if (act == "rehome") { const std::string n = p.name; remove(i); return n + " went to a new family"; }
    return "Unknown request";
}

// The photo studio's list (phone.cpp)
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
    if (sub == "buy") return phoneAct("buy", arg);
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
