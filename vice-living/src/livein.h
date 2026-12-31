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
void makeRoom(const std::string& id);  // every place in it changes: out for a moment
void forget(const std::string& id);
std::string meet(const std::string& label);
bool spot(Vector3* at, std::string* tap, std::string* hold);  // the prompt on them, while they're here
void use(bool hold);
bool sitsAt(Vector3* at);            // they're on a seat right now, here
bool liesAt(Vector3* at);            // they're in bed right now, here (v1.23)
void comeAlong();                    // you're going through a door that's far from its rooms (the motorhome's): with you, they do too (v1.23)
Ped person();                        // the one who lives with you, while they're in the world (v1.28)
bool awake();
bool follows();
bool company();                      // here and awake, and they'd come and sit with you (v1.23)
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace livein
namespace homes {  // homes.cpp has these for it
std::vector<livein::Spot> liveSpots(const std::string& id);  // worker fiber: the home you're in
extern bool g_tellSpots;             // lab
bool chairOut(livein::Spot* s);      // worker fiber (v1.29): a chair pushed in under a table is pulled out, so that somebody can sit on it
void chairsBack();                   // the evening is over: pushed in again
bool otherSits(const Ped& e, const Vector3& at, float hd, bool her, const Vector3& stand);  // worker fiber (v1.29): sat down by hand, where the game has no room for its own way
void otherUp(const Ped& e, const Vector3& stand);  // and up again
Ped gamePartner();                  // the game's own, wherever it keeps them
bool gamePartnerHere();             // the game's own is in the world near you
std::string homeHereId();
bool policeAfterYou();               // (v1.29) for something you did: not the star for being at your own place
bool stillAt(const std::string& id);
bool petPlace(const std::string& id, Vector3* at);
bool yourSeat(Vector3* at);         // you've been sitting there for a moment
bool between(const Vector3& a, const Vector3& b);  // worker fiber: something stands between two people (a wall, a window, tall furniture)
bool besideYou(const Vector3& from, livein::Spot* out);  // worker fiber: the place next to you on the same seat
}
