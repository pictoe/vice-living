// Regular expressions and letters for js.cpp (v1.30): a backtracking matcher for what the phone's pages use. Written for Vice Living.
#pragma once
#include <string>
#include <vector>

namespace re {
struct Set { bool no = false; std::vector<std::pair<char32_t, char32_t>> l; };  // ranges; {1, 'w'} and such stand for a whole kind of letter
struct Ins { int op, x = 0, y = 0; };
struct Prog {
    std::vector<Ins> c;
    std::vector<Set> sets;
    int groups = 1, loops = 0;
    bool icase = false, wide = false, lines = false, dots = false;
};
bool compile(const std::u16string& src, const std::u16string& flags, Prog* out, std::string* why);
bool search(const Prog& p, const std::u16string& s, size_t from, std::vector<int>* m);  // m: start and end of the whole and of each group, -1 when not there
char16_t lower(char16_t c);
char16_t upper(char16_t c);
char16_t base(char16_t c, char16_t* mark);  // the letter without its accent, and the accent
int collate(const std::u16string& a, const std::u16string& b);  // as a dictionary would: -1, 0, 1
}  // namespace re
