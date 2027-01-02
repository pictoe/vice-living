// The phone's pages straight into one picture on the graphics card (v1.31, issues #64 and #45). See glass.cpp.
#pragma once
#include "vise.h"
#include <cstdint>
#include <string>
#include <vector>

namespace glass {
// toLuau: a message for the phone's script. files: "pictures = files" in config.ini, the way up to 1.30
void start(const vise_host_api_v1* host, void (*toLuau)(const std::string&), bool (*files)());
void stop();
void opened(bool on);   // one of our apps is on screen, or isn't any more
bool on();              // it works on this PC: give pages here
// A page, top line first, 0x??RRGGBB; already in the colors the game takes, or still in the screen's own (light). Any thread.
void page(const uint32_t* px, int w, int h, int seq, bool light);
// The phone program's "frame" message: its picture is read here. false: it goes out as it is. Any thread.
bool frame(const std::wstring& scripts, const std::string& line);
bool tookBack();        // once after it stopped working in the middle: the last page is to be sent again
}  // namespace glass
