// Vice Living - the door of your own bar or club (v1.31): on a night with a program you can stand there yourself and say who comes in. Rules in atdoor.cpp.
#pragma once
#include "kerosene.h"
#include <string>

namespace atdoor {
bool on();
bool isThem(const Entity& e);
void close();
bool spot(const Vector3& me, Vector3* at, float* radius, std::string* label, std::string* tap, std::string* hold);  // for the prompt (homes.cpp)
void use(bool hold);
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace atdoor
