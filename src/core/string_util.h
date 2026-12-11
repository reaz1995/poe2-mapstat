// Small string helpers shared by the core.
#pragma once
#include <string>

inline bool startsWith(const std::string& s, const char* p) {
    return s.compare(0, std::char_traits<char>::length(p), p) == 0;
}
inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
// Campaign towns: G1_town, P1_Town (any case)
inline bool isTownId(const std::string& id) {
    std::string l = id;
    for (char& c : l)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return l.find("town") != std::string::npos;
}
