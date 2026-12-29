// ownclothes.cpp: pieces of clothing of your own (v1.21), from ViceLiving\clothes\*.txt.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace metaped { struct Worn; }
namespace own {
void early(void* module);  // from DllMain: the pictures' helper starts
struct Piece { uint32_t id; char who; int price; std::string name, group, about; bool street; };  // who: 'M' Jason's, 'F' Lucia's; street: the game's own, worn only by its people
std::vector<Piece> pieces();          // the ones the game has taken in
bool isOwn(uint32_t id);
bool owns(uint32_t id);
bool wears(uint32_t id);
void gain(uint32_t id);               // bought
void chose(uint32_t id);              // a store's piece the player puts on: ours in its place make way (else the keeper puts them back)
void wear(uint32_t id);               // on the lead you play (posts the job, says how it went)
// In a job: what's on already counts as put on from now, over what you came in with; `gone` (taken off for it) is off for good.
void stays(const std::vector<uint32_t>& ids, const std::vector<metaped::Worn>& was, const std::vector<uint32_t>& gone);
void takeOff(uint32_t id);
bool holding();
std::vector<uint32_t> lineOf(uint32_t id);  // the piece, what it's made from, and so on up to its shape
std::string about(uint32_t id);          // tests: what the game's list has on a piece
struct Paints { int main = -1, second = -1, weave = -1; uint32_t fabric = 0, print = 0, palette = 0, tint = 0; };
Paints paintsOf(uint32_t id);           // what it looks like: its colours 0xRRGGBB (-1 not known; weave: denim's wash, lace's threads), fabric, print, or its place in a palette
uint32_t catOf(uint32_t id);          // any piece's category, 0 if the game's list hasn't got it
void untellCreator(uint32_t item, const std::vector<uint32_t>& was, char who = 0);  // it didn't go on: what you wore of that kind before
void tellCreator(uint32_t item);      // a salon piece was sold: the Character Creator keeps it on
void hold(bool on);                   // the fitting room is open: what's on you now isn't what you wear
void beforeTrying();                  // it opens: the outfit the game keeps for you as it is now
void afterTrying();                   // it closed: that outfit as it was, whatever trying things on took out of it
void outfitChosen(const std::string& list);  // an outfit from the wardrobe at home is going on
}  // namespace own
