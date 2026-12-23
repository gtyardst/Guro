#include "pch.hpp"

#include <fstream>
#include <unordered_set>
#include <algorithm>
#include <cctype>

#include "whitelist.hpp"

namespace
{
    std::unordered_set<std::string> gWhitelist;
    bool gEnabled = false;

    std::string to_lower(std::string s)
    {
        std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }
}

void load_whitelist()
{
    std::ifstream istrm("whitelist.txt");
    if (!istrm.is_open())
    {
        gEnabled = false; // @note tidak ada whitelist.txt = whitelist MATI, semua bisa login
        return;
    }

    gEnabled = true;
    for (std::string line; std::getline(istrm, line); )
    {
        line.erase(line.begin(), std::find_if_not(line.begin(), line.end(), ::isspace));
        line.erase(std::find_if_not(line.rbegin(), line.rend(), ::isspace).base(), line.end());
        if (line.empty() || line.front() == '#') continue;
        gWhitelist.insert(to_lower(line));
    }
}

bool is_whitelisted(const std::string &growid)
{
    if (!gEnabled) return true;
    return gWhitelist.contains(to_lower(growid));
}