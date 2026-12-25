// story.cpp: is one of the game's missions on? Its scripts run then (v1.21, issue #17).
#pragma once
#include <string>
namespace story {
bool on();                 // a mission of the story's, right now (looked up twice a second)
const std::string& what(); // its script's name, or how it was told
void tick(double now);
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace story
