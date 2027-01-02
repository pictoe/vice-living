// Vice Living - the auction house (v1.31): every few days a home, a business or a car goes to whoever bids the most. Rules in auction.cpp.
#pragma once
#include "kerosene.h"
#include <string>

namespace auction {
bool live();                                                          // the bidding is on
std::string json();                                                   // for the phone: "auction":{...}, what's next
std::string phoneAct(const std::string& act, const std::string& id);  // go | bid | jump | leave
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace auction
