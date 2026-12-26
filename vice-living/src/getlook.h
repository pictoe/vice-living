// getlook.cpp: Get the Look (v1.22): what the people around you wear, as pieces the Boutique has.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace getlook {
void scan();                 // posts the job: who's near you, and what of theirs you can have
std::string json();          // the phone's list
void stale();                // the shop's list is another one now
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace getlook
