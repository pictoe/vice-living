// The mouse in the phone's apps (issue #67), when the game draws their pages and the player has switched it on: mouse.cpp.
#pragma once
#include <string>

namespace mouse {
struct News { float x, y; bool shown, moved; int left, right; float wheel; };  // x, y: in the page's pixels. The rest: since the last time
void open();                        // an app is on screen. The hook comes with the first tick() after it
void close();                       // none is: the hook goes
void stop();                        // the plugin is unloaded: the hook and its thread are gone when this returns
News tick();                        // once a frame, from the script's tick. Half a second without it, and the hook goes too
bool echo(const std::string& pad);  // this pad button is what another mod made of the mouse just now
void hide();                        // a key or the pad is used: the pointer goes till the mouse moves again
}  // namespace mouse
