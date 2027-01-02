// config.h (v1.28): ViceLiving\config.ini, a file to open in Notepad: what the mod may change in the world around you. Made for playing on a
// server: Server Mode turns off whatever could get in its way, and each of those has a switch of its own. A part asks may(...) right before
// it does such a thing, and does without when the answer is no.
#pragma once
#include "kerosene.h"
#include <string>

namespace config {
enum What {
    Clock,      // sleeping moves the clock on
    Police,     // a wanted level given by us
    People,     // people and animals made by us, or somebody of the street asked over
    Strangers,  // people moved out of your home, or put out of sight
    Saves,      // homes per save: a note of ours inside the game's save
    Deals,      // selling on the street
    Dirty,      // money from crime is dirty first
    Arrests,    // the police arrest you: it costs you more than the game takes
    BreakIns,   // breaking into houses nobody of ours owns
    Weather,    // storms, showers and fog of ours now and then
    Cars,       // the last owner's vehicles taken off your land
    Greetings,  // strangers wave or step back, by your name in the area (v1.30)
    kWhats
};
// Whole parts of the mod (v1.30, a player's wish): off, they aren't there from the next start of the game, for another mod to do that part. What
// you own of it is kept as it is and comes back with it.
enum Part { Homes, Garages, CarsPart, Businesses, Underworld, Boutique, Pets, kParts };
unsigned phoneKeys();    // the phone's buttons held down with keys of the player's own (key_up ...), as a pad's
bool part(Part p);       // as it was when the game started
const char* partOff(const std::string& what);  // a phone request's first word ("homes"): the name of its part when that's off; nullptr
bool serverMode();
bool console();         // on a PS5, under VIModLoader: what reads or changes the game's own code and lists by address stays off, and the phone draws itself
bool simpleMay();       // the phone's pages may be drawn by the game ([phone] simple isn't no)
bool may(What w);
void clockOn(int hours, int minutes);      // the clock moves on, when it may
bool person(uint64_t key, Vector3 at, float heading, Ped* out, std::string* why);  // somebody new in the world (or a pet), when that may be. Jobs only
void tick(double now);                   // the file was changed by hand: read again
std::string act(const std::string& id);  // the phone: "server_mode", or one of the names in the file
std::string json();
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace config
