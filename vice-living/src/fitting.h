// fitting.cpp: the Boutique's fitting room (v1.21).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace fitting {
struct Piece { uint32_t id; std::string cat, name, design, colour; int price; std::string group; };  // group: what it is, where cat is only "Originals"
void letGo();                                   // the part has faulted: you're given back, nothing else
bool frame(double now);                         // every frame; true: it has the screen
bool key(unsigned long k, int wasDown, int isUp); // true: it took the key
bool on();
std::string ask(uint32_t id);                   // the phone's Try It On
void bought(uint32_t id);
void drop();                                    // the phone was used for something else: a waiting Try It On is off
std::string lab(const std::string& sub, const std::string& arg);
// clothes.cpp has these for it
std::vector<Piece> pieces(char who);
char playing();                                 // 'M' Jason, 'F' Lucia, 0 someone else
bool owns(uint32_t id);
void buy(uint32_t id);
}  // namespace fitting
