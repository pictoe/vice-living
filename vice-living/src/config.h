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
    kWhats
};
bool serverMode();
bool may(What w);
void clockOn(int hours, int minutes);      // the clock moves on, when it may
bool person(uint64_t key, Vector3 at, float heading, Ped* out, std::string* why);  // somebody new in the world (or a pet), when that may be. Jobs only
void tick(double now);                   // the file was changed by hand: read again
std::string act(const std::string& id);  // the phone: "server_mode", or one of the names in the file
std::string json();
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace config
