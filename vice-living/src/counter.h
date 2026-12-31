// counter.h: work the counter of a place of yours (v1.29): customers, tips, and the regulars.
#pragma once
#include "kerosene.h"
#include <string>

namespace counter {
bool on();                                       // a shift is running
bool isThem(const Entity& e);                    // a customer of ours
bool spot(const Vector3& me, Vector3* at, float* radius, std::string* label, std::string* tap, std::string* hold);
void use(bool hold);
void tick(double now);
std::string regularsJson(int place);             // "regs":[[name, how well they know you 0..3, what they have], ...]
bool hasTill(int place);                  // you can work the counter there
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace counter
