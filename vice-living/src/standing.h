// Vice Living - your name around town (v1.30): how well each area knows you, and for what. Liked and feared, 0 to 100 each. What you do in an
// area moves them, and they move what your places there earn, what things cost you there and who dares to bother you. Rules in standing.cpp.
#pragma once
#include "kerosene.h"
#include <string>
#include <vector>

namespace standing {
// Something was done: in that area, or where you stand. What counts is in kDeeds (standing.cpp); anything else is ignored. Any script fiber.
void did(const std::string& area, const char* what, int times = 1);
void didHere(const char* what, int times = 1);

int liked(const std::string& area);      // 0 to 100
int feared(const std::string& area);
int takings(const std::string& area);    // percent more at your places there
int cheaper(const std::string& area);    // percent off what you buy there
int quieter(const std::string& area);    // percent of break-ins and troublemakers that don't dare
int protection(const std::string& area); // percent more from the shops you protect
int tips(const std::string& area);       // percent more or less for orders and at the counter: liked up, feared down
std::vector<std::string> known(int least);  // the areas that like or fear you at least that much (word.cpp)
int better(const std::string& area);     // better people look for work there: points on their skill roll

void midnight(std::vector<std::string>* news);
std::string phoneJson();
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace standing
