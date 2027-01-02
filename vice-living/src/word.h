// Vice Living - word gets around (v1.31): where your name counts, people tell you things first. Rules in word.cpp.
#pragma once
#include "kerosene.h"
#include <string>

namespace word {
int off(const std::string& id);          // percent off for that home or business, for you, today; 0 for all the others
void bought(const std::string& id);      // taken
void tick(double now);
std::string json();                      // for the phone: "word":{...} or "word":null
std::string phoneAct(const std::string& act, const std::string& id);   // pay | no: an offer to stay away
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace word
