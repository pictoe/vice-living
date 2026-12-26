// fitting.cpp: the Boutique's fitting room (v1.21).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace fitting {
struct Piece { uint32_t id; std::string cat, name, design, colour; int price; std::string group; float yaw = 0, z = 0, dist = 0; std::vector<uint32_t> set; };  // set: a whole look (v1.22), all of these at once
// yaw, z, dist: where the camera looks at it from (a tattoo), dist 0: by its group  // group: what it is, where cat is only "Originals"
void letGo();                                   // the part has faulted: you're given back, nothing else
bool frame(double now);                         // every frame; true: it has the screen
bool key(unsigned long k, int wasDown, int isUp); // true: it took the key
bool on();
uint32_t trying();                              // the piece being tried on; 0: none
std::string ask(uint32_t id);                   // the phone's Try It On
std::string look(const std::string& name, const std::vector<uint32_t>& ids);  // a whole look, and each of its pieces (v1.22)
void putOn(const std::vector<uint32_t>& ids);    // a look that's yours, on for good
void atStore(const std::string& name, const std::vector<std::string>& kinds, int street);  // the racks of a real store (v1.22): only these kinds (none: all); street 0 new clothes, 1 Street Style, 2 both
void bought(uint32_t id);
void lookBought();                              // the whole look is paid for and yours
bool taking();                                  // open, or just left: what's bought still goes on you
void drop();                                    // the phone was used for something else: a waiting Try It On is off
std::string lab(const std::string& sub, const std::string& arg);
// clothes.cpp has these for it
std::vector<Piece> pieces(char who);
char playing();                                 // 'M' Jason, 'F' Lucia, 0 someone else
bool owns(uint32_t id);
void buy(uint32_t id);
void buyAll(const std::vector<uint32_t>& ids);   // paid for at once; those you have are left out
bool paying();                                  // a purchase is still going through
}  // namespace fitting
