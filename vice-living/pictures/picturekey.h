// The name a clothes pack's picture has in the game: made from the pack, the file and what it's for. Used by ViceLiving.asi
// (ownclothes.cpp, for the prints) and by ViceLivingPictures.dll (which gives the game the picture under it).
#pragma once
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
namespace vlpic {
enum Kind { Art = 0, ArtLinear = 1, Relief = 2 };  // colours; colours taken as they are (some prints' layers); bumps (a normal map)
struct Ref { std::string file; Kind kind; uint64_t key; };
// Keys must come after the last of the game's own in the file they join (…3_3: FFFA9DDF…) and end in its number, 3.
inline uint64_t keyOf(const std::string& pack, const std::string& file, Kind kind) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (char c : pack + "/" + file + "|" + char('0' + kind)) h = (h ^ uint8_t(tolower(uint8_t(c)))) * 0x100000001B3ull;
    return 0xFFFE000000000000ull | (h & 0x0000FFFFFFFFFFFCull) | 3;
}
// "art.png relief.png" -> what each is; a 16-digit number is one of the game's own pictures. False: not a picture's name.
inline bool parse(const std::string& pack, const std::string& word, size_t place, Ref* out) {
    std::string f = word;
    Kind k = place == 1 ? Relief : Art;
    if (f.size() > 7 && f.compare(f.size() - 7, 7, ":linear") == 0) f.resize(f.size() - 7), k = ArtLinear;
    if (f.size() == 16 && f.find_first_not_of("0123456789ABCDEFabcdef") == std::string::npos) {
        *out = {"", k, strtoull(f.c_str(), nullptr, 16)};
        return true;
    }
    if (f.size() < 5 || f.find_first_of("\\/:*?\"<>|") != std::string::npos) return false;  // in the pack's own folder only
    std::string e = f.substr(f.size() - 4);
    for (char& c : e) c = char(tolower(uint8_t(c)));
    if (e != ".png") return false;
    *out = {f, k, keyOf(pack, f, k)};
    return true;
}
}  // namespace vlpic
