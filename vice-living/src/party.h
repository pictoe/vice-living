// party.h: friends at your home: a party (v1.21), or a few of them round a table for Card Night (v1.29, cards.cpp).
#pragma once
#include "kerosene.h"
#include <functional>
#include <string>
#include <vector>
namespace party {
struct Player { std::string name; float bold = 0.5f; bool sits = false; };  // bold: how they play; sits: in their place
std::string start(const std::string& id, const std::string& label);
// Card Night: PAID is called on the worker fiber once there's room for them; what it returns ("": fine) is told and nobody comes
std::string cardNight(const std::string& id, const std::string& label, std::function<std::string()> paid);
std::vector<Player> players();
std::string stop();
std::string hereId();
std::string endingId();
bool cardsOn();
bool atCards();                       // from the first guest till the last one is out
bool seatTaken(const Vector3& at);    // one of theirs has that seat, or is on the way to it
}  // namespace party
