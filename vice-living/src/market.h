// Vice Living - a home of yours on the open market (v1.31): ask your own price, people come to see it, and you show them around. Rules in market.cpp.
#pragma once
#include "kerosene.h"
#include <string>

namespace market {
std::string json(const std::string& id);                              // for the phone: ,"market":{...} on a home of yours that can be sold this way
std::string news();                                                   // and "offers":[...]: who waits for an answer
std::string phoneAct(const std::string& act, const std::string& id);  // list ID:K | off ID | take ID | more ID | no ID
void forget(const std::string& id);                                   // sold, let or gone
bool isThem(const Entity& e);
bool busy();                                                          // somebody is at the door for it, or looking around
bool knocking(const std::string& id);                                 // the front door's prompt says so
bool opened();                                                        // a real door stands open for them
void answer();
bool spot(const Vector3& me, Vector3* at, std::string* label, std::string* tap, std::string* hold);
void use(bool hold);
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace market
