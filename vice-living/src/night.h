// Vice Living - a night at your place (v1.31): tonight's program at a restaurant, bar or club of yours. Paid up front, full or empty by what the
// area thinks of you, and when you're there the people are really inside. Rules in night.cpp.
#pragma once
#include "kerosene.h"
#include <string>
#include <vector>

namespace night {
std::string json(int place);                          // for the phone: ,"eve":{...} on a place that can have one
std::string phoneAct(const std::string& act, const std::string& id);   // book  PLACE:PROGRAM | end PLACE
void sold(const std::string& id);
int doorOpen();                                       // atdoor.cpp: the place with a program on right now whose door nobody stood at yet, or -1
int fullNow();                                        // percent
void fromDoor(int place, int more, int lost);         // what you let in there
void doorDone(int place, int stars);
bool isThem(const Entity& e);
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, int* who);   // for the prompt (homes.cpp)
void use(int who);
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace night
