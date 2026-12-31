// burglary.h: breaking into houses that aren't yours (v1.28). What the rest of the mod asks of it.
#pragma once
#include "kerosene.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace burglary {
struct Offer { Vector3 at{}; float radius = 2.f; int nr = 0; std::string label, tap; };
bool inside();                                   // you're in somebody's house: only what's here counts as a prompt
std::vector<Offer> offers(const Vector3& me);    // the door you picked, and in the house whatever is within reach
std::string marked();                            // the house you picked: no clean-up there
void use(int nr);
bool isThem(const Entity& e);
// For cleaner.cpp (v1.29): one movement at TO, HALF once that share of it is over (false: broken off, nothing done); and the clip for picking up what lies UP m above the floor
bool move(const char* dict, float seconds, float speed, const Vector3& to, float share, const std::function<void()>& half);
const char* grab(float up, bool bag);
int64_t loot();                                  // what the fence pays for what you still have
int64_t sold();                                  // ... and it's his now
void seized();                                   // the police have it
void tick(double now);
std::string phoneJson();
std::string phoneAct(const std::string& act, const std::string& id);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace burglary
// homes.cpp has these for it: the houses of the game that nobody of ours owns
namespace homes {
struct Stranger { std::string id, label, area, kind; Vector3 door{}, in{}; float heading = 0, floor = 0; int64_t price = 0; };  // DOOR: outside it, your back to it (HEADING); IN: just inside it; FLOOR: how high its floor is
struct Lying { Entity e; uint64_t key = 0; Vector3 at{}; };  // a thing of the house's own: its middle
std::vector<Stranger> strangers(const Vector3& from, float hi);
void goInto(const std::string& id);              // the way Look Inside does it
void goOutOf(const std::string& id);
bool inHouse(const std::string& id);
std::vector<Lying> lying(const std::string& id, bool (*wanted)(uint64_t key));
void outOfSight(const Entity& e, bool gone);     // a thing of the house's own: taken, or back
float floorUnder(const Vector3& at, float otherwise);  // the building's floor straight below
void dark(double secs);     // the screen, for so long
void lightIn(double secs);  // and light again after so long at the most
bool wallTo(const Vector3& a, const Vector3& b, bool glass = false); // the building itself is between them
}  // namespace homes
