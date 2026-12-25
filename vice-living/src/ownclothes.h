// ownclothes.cpp: pieces of clothing of your own (v1.21), from ViceLiving\clothes\*.txt.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace own {
void early(void* module);  // from DllMain: the pictures' helper starts
struct Piece { uint32_t id; char who; int price; std::string name, group, about; };  // who: 'M' Jason's, 'F' Lucia's
std::vector<Piece> pieces();          // the ones the game has taken in
bool isOwn(uint32_t id);
bool owns(uint32_t id);
bool wears(uint32_t id);
void gain(uint32_t id);               // bought
void wear(uint32_t id);               // on the lead you play (posts the job, says how it went)
void takeOff(uint32_t id);
void hold(bool on);                   // the fitting room is open: what's on you now isn't what you wear
void outfitChosen(const std::string& list);  // an outfit from the wardrobe at home is going on
}  // namespace own
