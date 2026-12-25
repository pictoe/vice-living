// livein.cpp: Jason or Lucia lives at a home of yours (v1.21).
#pragma once
#include <string>
#include <vector>
namespace livein {
enum class Kind { Bed, Seat, Kitchen, Floor };
struct Spot { Kind kind = Kind::Floor; Vector3 at{}; float heading = 0; Vector3 stand{}; std::string name; bool sofa = false, bad = false; Vector3 mid{}; Entity on{}; };  // on: the bed or seat itself; stand: the floor beside it; sofa: room for two (mid: between them); bad: they couldn't sit there
void tick(double now);
std::string home();                 // the home's id, "" when nobody lives with you
std::string name();                 // the one you aren't playing
std::string line();                 // what they're up to
bool isThem(const Entity& e);
std::string moveIn(const std::string& id, const std::string& label);
std::string moveOut();
void forget(const std::string& id);
std::string meet(const std::string& label);
bool spot(Vector3* at, std::string* tap, std::string* hold);  // the prompt on them, while they're here
void use(bool hold);
bool sitsAt(Vector3* at);            // they're on a seat right now, here
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace livein
namespace homes {  // homes.cpp has these for it
std::vector<livein::Spot> liveSpots(const std::string& id);  // worker fiber: the home you're in
Ped gamePartner();                  // the game's own, wherever it keeps them
bool gamePartnerHere();             // the game's own is in the world near you
std::string homeHereId();
bool stillAt(const std::string& id);
bool petPlace(const std::string& id, Vector3* at);
}
