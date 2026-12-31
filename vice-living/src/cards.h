// cards.h: Card Night (v1.29): friends come over, sit down, and you play Five Card Draw with them on the phone.
#pragma once
#include <string>
namespace cards {
void tick(double now);
bool on();                 // a table is open: the phone's requests are read quicker
std::string request(const std::string& act, const std::string& arg);  // from the phone: open|HOME:STAKE | deal | fold | call | raise | change|BITS | again | leave
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace cards
