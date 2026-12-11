#include "area_tables.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

#include "string_util.h"

bool knownName(const std::string& n) {
    std::string l;
    for (char c : n) l += (char)tolower((unsigned char)c);
    return !n.empty() && l != "unknown";
}

void AreaTable::parse(const std::string& text) {
    m_e.clear();
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k.empty() || has(k)) continue;
        m_e.push_back({k, v.empty() ? "unknown" : v});
    }
}

std::string AreaTable::text(const char* header) const {
    std::string s = header;
    for (auto& [k, v] : m_e) s += k + " = " + v + "\n";
    return s;
}

std::string AreaTable::name(const std::string& key) const {
    for (auto& [k, v] : m_e)
        if (k == key) return knownName(v) ? v : "";
    return "";
}

bool AreaTable::has(const std::string& key) const {
    for (auto& e : m_e)
        if (e.first == key) return true;
    return false;
}

bool AreaTable::add(const std::string& key, const std::string& name) {
    if (key.empty() || has(key)) return false;
    // next to the zones of the same act, so the file stays in campaign order
    std::string act = actKeyOf(key);
    size_t at = m_e.size();
    if (!act.empty())
        for (size_t i = 0; i < m_e.size(); ++i)
            if (actKeyOf(m_e[i].first) == act) at = i + 1;
    m_e.insert(m_e.begin() + (long)at, {key, knownName(name) ? name : "unknown"});
    return true;
}

bool AreaTable::mergeFrom(const AreaTable& newer) {
    bool changed = false;
    for (auto& [k, v] : newer.m_e) {
        if (!has(k)) {
            changed |= add(k, v);
            continue;
        }
        for (auto& e : m_e)
            if (e.first == k && !knownName(e.second) && knownName(v)) e.second = v, changed = true;
    }
    return changed;
}

bool AreaTable::rename(const std::string& key, const std::string& name) {
    for (auto& e : m_e)
        if (e.first == key) {
            if (e.second == name) return false;
            e.second = name;
            return true;
        }
    return false;
}

bool replaceRetired(AreaTable& mine, const AreaTable& base, const std::vector<RetiredName>& retired) {
    bool changed = false;
    for (auto& r : retired) {
        std::string b = base.name(r.key);
        if (b.empty() || b == r.oldName) continue;
        for (auto& [k, v] : mine.entries())
            if (k == r.key && v == r.oldName) {
                changed |= mine.rename(k, b);
                break;
            }
    }
    return changed;
}

bool followBakedOrder(AreaTable& mine, const AreaTable& base) {
    AreaTable out;
    for (auto& [k, v] : base.entries())
        if (mine.has(k))
            for (auto& e : mine.entries())
                if (e.first == k) out.add(k, e.second);
    for (auto& [k, v] : mine.entries()) out.add(k, v);
    if (out.text("") == mine.text("")) return false;
    mine = out;
    return true;
}

AreaTable& zoneTable() {
    static AreaTable t;
    return t;
}

AreaTable& actTable() {
    static AreaTable t;
    return t;
}

#include "retired_areas.inc"

bool isRetiredArea(const std::string& id) {
    auto end = kRetiredAreas + kRetiredAreaCount;
    auto it = std::lower_bound(kRetiredAreas, end, id, [](const char* a, const std::string& b) { return a < b; });
    return it != end && id == *it;
}

std::string actKeyOf(const std::string& a) {
    size_t i = a.compare(0, 2, "C_") == 0 ? 2 : 0;
    if (i >= a.size() || (a[i] != 'G' && a[i] != 'P')) return "";
    size_t j = i + 1;
    while (j < a.size() && isdigit((unsigned char)a[j])) ++j;
    if (j == i + 1 || (j < a.size() && a[j] != '_')) return "";
    return a.substr(0, j);
}
