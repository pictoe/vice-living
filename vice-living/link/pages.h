// The simple phone (v1.30): Vice Living's own pages (phone\app\app.js) run inside the game, without the phone program (WebView2): on a PC where that
// can't start, by choice, and on the PS5. It answers the same messages with the same kind of pictures. See pages.cpp.
#pragma once
#include <string>

namespace pages {
// All from one thread of the outside's; the pages run on a thread of their own.
// phoneDir: <ViceLiving>\phone; scripts: the game's scripts folder, where its pictures go; strips: small ones (the PS5)
void start(const std::wstring& phoneDir, const std::wstring& scripts, bool strips);
void stop();
bool hovering();  // true: the last {"t":"mouse","a":"move"} still waits for its turn. Else the next one may be sent
void send(const std::string& json);  // what the script says: {"t":"open","app":"cars"}, {"t":"pad","b":"down"}, {"t":"close"}, {"t":"reply",...}
bool next(std::string* json);        // what it should hear: {"t":"apps",...}, {"t":"frame",...}, {"t":"exit"}, {"t":"call",...}; a line without { is for the log
void note(const std::string& line);  // one for the log
// tools\pages_check: one page after the other, without a thread. What the page wrote, and its rows
std::string check(const std::wstring& phoneDir, const std::string& app, const std::string& hash, bool rows);
std::string look(const std::wstring& phoneDir, const std::string& app, const std::string& hash, const std::string& buttons, bool strips);  // a PNG of it, after some presses ("dda")
}  // namespace pages
