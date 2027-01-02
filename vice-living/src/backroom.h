// Vice Living - a back room (v1.30): cards after hours in a restaurant, bar or club of yours. It brings in dirty money every night, warms the
// police up, and you can sit down yourself (cards.cpp has the table). Rules in backroom.cpp.
#pragma once
#include "kerosene.h"
#include <string>
#include <vector>

namespace backroom {
bool on(const std::string& id);                       // that place has one, and it isn't shut
// May you sit down there now? "" if so, else why not. AT, NAME: where it is and what it's called
std::string canPlay(const std::string& id, Vector3* at, std::string* name);
std::string json(int place);                          // for the phone: ,"back":{...} on a place that has one or could
void midnight(std::vector<std::string>* news);
void sold(const std::string& id);
std::string phoneAct(const std::string& act, const std::string& id);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace backroom
