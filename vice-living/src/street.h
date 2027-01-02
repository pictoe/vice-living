// street.h: people on the street who know you (v1.30).
#pragma once
#include "kerosene.h"
#include <string>
namespace street {
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}
