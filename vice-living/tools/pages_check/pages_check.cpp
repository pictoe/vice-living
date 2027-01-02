// pages_check FOLDER LIST OUT [rows]: the pages named in LIST ("app hash" on each line), run by the simple phone's own engine, one file for all of them.
// pages_check FOLDER pictures OUTFOLDER "app #hash|buttons" ...: how pages look, as PNG files (buttons: d u l r a b).
// tools\pages_check\compare.js makes the list and compares what comes out with what Node makes of the same pages.
#include <cstdio>
#include <fstream>
#include <string>

#include "../../link/pages.h"

int wmain(int n, wchar_t** a) {
    if (n < 4) return puts("pages_check FOLDER LIST OUT [rows]"), 1;
    if (std::wstring(a[2]) == L"pictures") {
        for (int i = 4; i < n; ++i) {
            std::string l;
            for (const wchar_t* c = a[i]; *c; ++c) l += char(*c);
            const size_t b = l.find('|');
            const std::string page = l.substr(0, b), press = b == std::string::npos ? "" : l.substr(b + 1);
            const size_t s = page.find(' ');
            std::ofstream(std::wstring(a[3]) + L"\\look" + std::to_wstring(i - 3) + L".png", std::ios::binary) << pages::look(a[1], page.substr(0, s), s == std::string::npos ? "" : page.substr(s + 1), press, press.find('s') != std::string::npos);
        }
        return 0;
    }
    std::ifstream in(a[2]);
    std::ofstream out(a[3], std::ios::binary);
    std::string l;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t s = l.find(' ');
        if (l.empty()) continue;
        out << "=== " << l << "\n" << pages::check(a[1], l.substr(0, s), s == std::string::npos ? "" : l.substr(s + 1), n > 4) << "\n";
    }
    return 0;
}
