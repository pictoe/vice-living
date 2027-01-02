// The simple phone's painter (v1.30): a page's rows as a picture, in the look of app.css. Shapes are painted here; letters and photos come from
// GDI+, and only through calls that VIModLoader on the PS5 has too. See pages.cpp.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace paint {
struct Line {  // one row of a page: what it is, its texts, whether it can be chosen
    std::vector<std::u16string> v;
    bool can = false;
    int grid = 0, cols = 1;
    std::u16string pic;
};
struct Place { float x, y, w, h; };  // in the picture's pixels
struct Page {
    std::vector<const Line*> rows;
    int focus = -1;
    std::u16string title, sub, toast;
    uint32_t color = 0x3dd68c, deep = 0x15803d;
    bool rtl = false, follow = true;  // follow: the chosen row is brought into sight
    std::wstring dir;  // where its pictures are
    std::vector<Place>* places = nullptr;  // where each of the rows is now, for the mouse
};
// Paints it into px (w x h); *scroll is where the page stands (345 units across) and is moved so that the chosen row shows.
void draw(const Page& p, float* scroll, uint32_t* px, int w, int h);
std::string png(const uint32_t* px, int w, int h, int fullW, int fullH, bool game = true);  // fullW x fullH: gray beyond the page; game: in the colors it takes
void done();  // lets letters and photos go
}  // namespace paint
