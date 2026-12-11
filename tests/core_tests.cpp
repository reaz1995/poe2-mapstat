// Tests of the portable core (src/core): log lines, name tables, experience, steps presets, the tracker.
// Linux / WSL, from the repo root:
//   mkdir -p build-tests && g++ -std=c++20 -O1 -Isrc/core tests/core_tests.cpp src/core/*.cpp -o build-tests/core_tests && build-tests/core_tests
// Every case starts from its own fresh state; exit code 1 when a check fails.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "area_tables.h"
#include "experience.h"
#include "log_line.h"
#include "steps.h"
#include "string_util.h"
#include "tracker.h"

namespace fs = std::filesystem;
static int gFail = 0, gPass = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (c) ++gPass;                                                  \
        else ++gFail, printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
    } while (0)

static std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

static void loadTables() {
    zoneTable().parse(readFile("tables/zones.txt"));
    actTable().parse(readFile("tables/acts.txt"));
}

static std::string line(uint32_t tick, const std::string& msg) {
    char b[64];
    snprintf(b, sizeof b, "2026/12/11 10:%02u:%02u %u 1a2b3c4d [INFO Client 42] ", tick / 60000 % 60, tick / 1000 % 60,
             tick);
    return b + msg;
}

static void enter(Tracker& t, uint32_t& tick, const std::string& area, int level, uint32_t seed, const std::string& name) {
    t.feed(line(tick, "Generating level " + std::to_string(level) + " area \"" + area + "\" with seed " +
                          std::to_string(seed)));
    tick += 2000;
    t.feed(line(tick, "[LOADING SCREEN] (" + name + ") Duration = 2.0"));
    t.feed(line(tick, "[SCENE] Set Source [" + name + "]"));
}

static void testLogLine() {
    LogLine l;
    CHECK(parseLine("2026/11/01 21:13:15 604497796 2caa229f [DEBUG Client 1234] Generating level 1 area \"G1_1\"", l));
    CHECK(l.date == "2026/11/01" && l.time == "21:13:15" && l.tick == 604497796u);
    CHECK(l.hash == "2caa229f" && l.level == "DEBUG");
    CHECK(l.msg == "Generating level 1 area \"G1_1\"");
    CHECK(parseLine("2026/11/01 21:13:15 1 a [INFO Client 1] text\r", l) && l.msg == "text");
    CHECK(!parseLine("not a log line", l));
    CHECK(!parseLine("", l));
}

static void testAreaTables() {
    CHECK(actKeyOf("G1_2") == "G1");
    CHECK(actKeyOf("C_G2_3") == "C_G2");
    CHECK(actKeyOf("P1_4") == "P1");
    CHECK(actKeyOf("G5_town") == "G5");
    CHECK(actKeyOf("MapAshlands").empty());
    CHECK(actKeyOf("Gx_1").empty());

    AreaTable t;
    t.parse("# c\nG1_1 = A\nG1_2 = unknown\nG2_1 = B\nG1_1 = dup\n");
    CHECK(t.entries().size() == 3);
    CHECK(t.name("G1_1") == "A" && t.name("G1_2").empty() && t.name("nope").empty());
    CHECK(t.add("G1_3") && t.entries()[2].first == "G1_3");  // next to its act
    CHECK(!t.add("G1_3"));
    AreaTable newer;
    newer.parse("G1_2 = Filled\nG1_1 = Other\nG3_1 = C\n");
    CHECK(t.mergeFrom(newer));
    CHECK(t.name("G1_2") == "Filled" && t.name("G1_1") == "A" && t.has("G3_1"));

    // the repo tables: every campaign zone's act is named, no duplicate ids, acts 5 and 6 known
    loadTables();
    std::set<std::string> seen;
    bool dup = false, unnamedAct = false;
    for (auto& [k, v] : zoneTable().entries()) {
        dup |= !seen.insert(k).second;
        std::string a = actKeyOf(k);
        if (!a.empty() && actTable().name(a).empty()) unnamedAct = true, printf("  act of %s has no name\n", k.c_str());
    }
    CHECK(!dup && !unnamedAct);
    CHECK(actTable().name("G5") == "Act 5" && actTable().name("G6") == "Act 6");
    CHECK(zoneTable().name("G5_1") == "Oriath Harbour" && zoneTable().name("G6_6_2") == "Nexus of Nightmare");
    CHECK(Tracker::actOf("G5_town") == "Act 5");
}

static void testExperience() {
    CHECK(xp::toNextLevel(1) == 525);
    CHECK(xp::toNextLevel(99) == 4250334444ull - 3932818530ull);
    CHECK(xp::toNextLevel(100) == 0 && xp::toNextLevel(0) == 0);
    CHECK(xp::monsterExp(1) == 17 && xp::monsterExp(50) == 9703 && xp::monsterExp(99) == 100000);
    CHECK(xp::monsterExp(0) == 17 && xp::monsterExp(150) == 100000);  // clamped
    CHECK(xp::safeRange(1) == 3 && xp::safeRange(32) == 5);
    CHECK(xp::penaltyMultiplier(50, 53) == 1.0);
    CHECK(xp::penaltyMultiplier(50, 70) < 1.0);
    for (int lvl : {1, 30, 60, 90, 99}) {
        int b = xp::bestArea(lvl);
        CHECK(b >= 1 && b <= 99);
        CHECK(xp::expectedExp(lvl, b) >= xp::expectedExp(lvl, lvl));
    }
}

static void testStepsParse() {
    auto d = steps::parseDoc(
        "+ Act 1\nClearfell:\n  Kill Beira\n    Reward: cold res\n  (op) Chest\n  Notes\n    hint\n"
        "The Grim Tangle -> Clearfell\n  Back\n+\nNotes\n  every zone\n");
    CHECK(d.steps.size() == 3);
    CHECK(d.steps[0].zone == "Clearfell" && d.steps[0].text == "Kill Beira" && d.steps[0].sub.size() == 1);
    CHECK(d.steps[1].optional && d.steps[1].text == "Chest");
    CHECK(d.steps[2].from == "The Grim Tangle" && d.steps[2].zone == "Clearfell");
    CHECK(d.notes.size() == 1 && d.zoneNotes.size() == 1);
    CHECK(steps::forZone(d.steps, "clearfell").size() == 2);
    CHECK(steps::forZone(d.steps, "Clearfell", nullptr, "The Grim Tangle").size() == 1);
    std::string t = "[Art/x.dds] Buy";
    CHECK(steps::takeIcon(t) == "Art/x.dds" && t == "Buy");
    t = "[1/3] count";
    CHECK(steps::takeIcon(t).empty() && t == "[1/3] count");
    steps::Progress p;
    p.set(d.steps[0], true);
    steps::Progress q;
    q.load(p.save());
    CHECK(q.isDone(d.steps[0]) && !q.isDone(d.steps[1]));
}

// every preset that comes with the app names only zones the tables know (the campaign presets follow the game)
static void testPresets() {
    loadTables();
    std::set<std::string> names;
    for (auto& [k, v] : zoneTable().entries()) names.insert(steps::lower(v));
    int files = 0;
    for (auto& e : fs::directory_iterator("download/StepsPresets")) {
        if (e.path().extension() != ".yaml") continue;
        ++files;
        auto d = steps::parseDoc(readFile(e.path()));
        CHECK(!d.steps.empty());
        for (auto& s : d.steps) {
            bool ok = names.count(steps::lower(s.zone)) && (s.from.empty() || names.count(steps::lower(s.from)));
            if (!ok) printf("  %s: unknown zone \"%s\" (from \"%s\")\n", e.path().filename().string().c_str(),
                            s.zone.c_str(), s.from.c_str());
            CHECK(ok);
            if (s.text.empty()) printf("  %s: empty step under %s\n", e.path().filename().string().c_str(), s.zone.c_str());
            CHECK(!s.text.empty());
        }
    }
    CHECK(files >= 3);
}

static void testTrackerMaps() {
    loadTables();
    Tracker t;
    uint32_t tick = 100000;
    enter(t, tick, "HideoutCanal", 65, 1, "Canal Hideout");
    CHECK(t.inHideoutNow && !t.hasCurrent);
    tick += 5000;
    enter(t, tick, "MapAshlands", 79, 111, "Ashlands");
    CHECK(t.hasCurrent && t.cur.areaId == "MapAshlands" && t.cur.level == 79);
    tick += 60000;
    enter(t, tick, "HideoutCanal", 65, 1, "Canal Hideout");
    CHECK(t.hasCurrent);  // paused in the hideout, not finished yet
    tick += 5000;
    enter(t, tick, "MapAshlands", 79, 111, "Ashlands");  // same seed: the same run resumes
    CHECK(t.history.empty() && t.cur.entries == 2);
    tick += 30000;
    enter(t, tick, "HideoutCanal", 65, 1, "Canal Hideout");
    tick += 5000;
    enter(t, tick, "MapDocks", 80, 222, "Docks");  // new seed: the first run is finished
    CHECK(t.history.size() == 1 && t.history[0].areaId == "MapAshlands");
    CHECK(t.history[0].activeMs >= 90000 && t.history[0].activeMs < 100000);
    CHECK(t.cur.areaId == "MapDocks");

    // serialize / deserialize keep the runs; the open map is saved too (crash safety) and comes back finished
    Tracker u;
    u.deserialize(t.serialize());
    CHECK(u.history.size() == 2 && u.history[0].areaId == "MapAshlands" && u.history[0].seed == 111);
    CHECK(u.history[1].areaId == "MapDocks" && !u.hasCurrent);
}

static void testTrackerCampaign() {
    loadTables();
    Tracker t;
    uint32_t tick = 100000;
    enter(t, tick, "G5_1", 54, 5, "Oriath Harbour");
    CHECK(t.curZone == 0 && t.zones.size() == 1 && t.zones[0].areaId == "G5_1");
    tick += 120000;
    enter(t, tick, "G5_town", 60, 1, "The Hideaway");
    CHECK(t.zones.size() == 2 && t.zones[1].town);
    CHECK(t.zones[0].activeMs >= 120000 && t.zones[0].activeMs < 125000);
    tick += 10000;
    enter(t, tick, "G5_1", 54, 5, "Oriath Harbour");  // same seed within the window: resumed
    CHECK(t.zones.size() == 2 && t.zones[0].entries == 2);
    CHECK(Tracker::isCampaign("G6_6_2") && Tracker::isCampaign("P1_1") && !Tracker::isCampaign("MapAshlands"));
    int lvl = 0;
    t.onLevelUp = [&](const std::string& n, int l, const LogLine&) { lvl = n == "Rez" ? l : -1; };
    t.feed(line(tick + 1000, ": Rez (Witch) is now level 55"));
    CHECK(lvl == 55);
}

// fixes of the review: town ids in any case, a worker tracker leaves the shared tables alone, stored ticks are only
// reused during the start-up replay, the campaign start date is kept
static void testFixes() {
    CHECK(isTownId("G1_town") && isTownId("P1_Town") && !isTownId("G1_2"));

    loadTables();
    size_t before = zoneTable().entries().size();
    AreaTable copy = zoneTable();
    Tracker w;
    w.ownZoneNames = &copy;
    uint32_t tick = 100000;
    enter(w, tick, "G9_1", 70, 9, "Some New Zone");
    CHECK(zoneTable().entries().size() == before && !zoneTable().has("G9_1"));
    CHECK(w.newTableIds.size() == 1 && w.newTableIds[0] == "G9_1");
    CHECK(!w.tablesChanged);
    enter(w, tick, "G5_1", 54, 5, "Oriath Harbour");
    CHECK(w.newTableIds.size() == 1);  // known ids are not collected

    // a map left at a high tick (before a reboot) and re-entered at a low one: no time from the future
    Tracker t;
    tick = 30000000;
    enter(t, tick, "MapDocks", 80, 7, "Docks");
    tick += 60000;
    enter(t, tick, "HideoutCanal", 65, 1, "Canal Hideout");
    t.cur.countedTick = tick;  // as a stored row has it
    uint32_t low = 200000;     // the PC rebooted
    enter(t, low, "MapDocks", 80, 7, "Docks");
    low += 10000;
    enter(t, low, "HideoutCanal", 65, 1, "Canal Hideout");
    CHECK(t.cur.activeMs < 2ull * 60 * 60 * 1000);  // minutes, not days

    Tracker c;
    tick = 100000;
    enter(c, tick, "G1_1", 1, 3, "The Riverbank");
    CHECK(c.campaignStartDate == "2026/12/11");
    Tracker d;
    d.deserialize(c.serialize());
    CHECK(d.campaignStartDate == "2026/12/11" && d.campaignStartTime == c.campaignStartTime);
    c.resetCampaign(tick, "11:00:00", "2026/12/12");
    CHECK(c.campaignStartDate == "2026/12/12");
}

int main() {
    if (!fs::exists("tables/zones.txt")) {
        printf("run from the repo root\n");
        return 2;
    }
    testLogLine();
    testAreaTables();
    testExperience();
    testStepsParse();
    testPresets();
    testTrackerMaps();
    testTrackerCampaign();
    testFixes();
    printf("%d passed, %d failed\n", gPass, gFail);
    return gFail ? 1 : 0;
}
