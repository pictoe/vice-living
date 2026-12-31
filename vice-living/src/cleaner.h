// cleaner.h: "Clean-Up" in the Underworld app (v1.29): somebody else's house, somebody else's night, and it has to look as if nothing had been.
#pragma once
#include "kerosene.h"
#include <string>
#include <vector>

namespace cleaner {
struct Offer { Vector3 at{}; float radius = 2.f; int nr = 0; std::string label, tap, hold; };
bool inside();                                   // you're at work in there: only what's here counts as a prompt
std::vector<Offer> offers(const Vector3& me);    // the door they left open, and in the house whatever is within reach
std::string marked();                            // the house you took on: no burglary there
void use(int nr, bool hold);
void seized();                                   // the police have you: the job is off
void tick(double now);
std::string phoneJson();
std::string phoneAct(const std::string& act, const std::string& id);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace cleaner
// homes.cpp has these for it
namespace homes {
std::vector<Vector3> openFloors(const std::string& id, int most);  // jobs only: clear places on the floor all over the house you're in, away from the way in
bool chore(bool mop, const Vector3& at, double secs);              // jobs only: you sweep or mop there. False: you walked off, nothing was done
}  // namespace homes
