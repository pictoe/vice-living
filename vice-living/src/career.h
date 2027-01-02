// Vice Living - the career (v1.24): from a bag and $500 to the whole city, in eight chapters. What the rest of the mod tells it, and
// asks it. The rules are career.cpp's; it keeps its notes in career.ini.
#pragma once
#include <string>
#include <vector>

namespace career {
// Something was done that a goal may count: motel, work, wreck, fixed, flip, furniture, bed, restock, shift, hire, trouble, party, pet,
// clothes, cleared, car, protect, hideout. Counted from the start of the career, so nothing done early is lost. Any script fiber.
void did(const char* what, int n = 1);

// A career from nothing: what you owned before it rests until it's over. It earns nothing, costs nothing and can't be sold.
bool rests(const std::string& id);        // a home's, a business's or a garage's id, or "car.<its name>"
void alsoRests(const std::string& was, const std::string& id);  // garage.cpp: that one has another name now
std::string restsText();                  // why it can't be sold

// Crane, the rival (from chapter 5 on).
bool around();                            // there, and still owning something
bool cranes(const std::string& bizId);    // a place of Crane's
int asks(const std::string& bizId);       // what a place costs, in percent of its price: 100, or what Crane wants for it
std::vector<int> doors();                  // the places of Crane's with people at the door now
int doorFor(int biz);                     // how many of Crane's people stand at the door of that place now; 0: none
void doorOver(int biz, bool won);         // trouble.cpp: how it went there
bool sends(double now);                   // it's time for Crane's people to turn up at one of your places
void sent();                              // and they're on their way
void midnight(std::vector<std::string>* news);

bool cheapWreck();                        // chapter 2 has a wreck in the Cars app that a beginner can pay
void begun(bool fromNothing);             // economy.cpp: the fresh start is made
void finish();                            // and what was put aside is back: the career is over
}  // namespace career
