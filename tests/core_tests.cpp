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
#include "dds.h"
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
    for (auto& [k, v] : zoneTable().entries())
        if (!isRetiredArea(k)) names.insert(steps::lower(v));  // zones of the current game only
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
    CHECK(files == 1);  // only the current campaign preset is shared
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

// A DDS file: header with the pixel format, then `data`.
static std::string ddsFile(int w, int h, uint32_t pfFlags, const char* fourcc, uint32_t bpp, const uint32_t masks[4],
                           const std::string& data) {
    std::string b(128, '\0');
    auto put = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) b[at + i] = (char)(v >> (8 * i));
    };
    b.replace(0, 4, "DDS ");
    put(4, 124), put(12, (uint32_t)h), put(16, (uint32_t)w), put(76, 32), put(80, pfFlags);
    if (fourcc) b.replace(84, 4, fourcc);
    put(88, bpp);
    for (int i = 0; i < 4; ++i) put(92 + 4 * i, masks ? masks[i] : 0);
    return b + data;
}

static void testDds() {
    const uint32_t m[4] = {0xff, 0xff00, 0xff0000, 0xff000000u};
    std::string px = {'\x10', '\x20', '\x30', '\x40', '\x50', '\x60', '\x70', '\x7f'};  // 2x1 RGBA by masks
    dds::Image img;
    CHECK(dds::decode(ddsFile(2, 1, 0x41, nullptr, 32, m, px), img));
    CHECK(img.w == 2 && img.h == 1 && img.rgba.size() == 8 && img.rgba[0] == 0x10 && img.rgba[3] == 0x40 &&
          img.rgba[7] == 0x7f);
    // BC1 4x4, colour 0 = pure red (565: 0xF800), every index 0
    std::string bc1 = {'\x00', '\xF8', '\x00', '\x00', '\0', '\0', '\0', '\0'};
    CHECK(dds::decode(ddsFile(4, 4, 4, "DXT1", 0, nullptr, bc1), img));
    CHECK(img.w == 4 && img.rgba[0] == 255 && img.rgba[1] == 0 && img.rgba[2] == 0 && img.rgba[3] == 255);
    // cut short: fails, and `out` keeps what it had
    dds::Image keep;
    keep.w = 7;
    std::string err;
    CHECK(!dds::decode(ddsFile(4, 4, 4, "DXT1", 0, nullptr, bc1.substr(0, 4)), keep, &err) && keep.w == 7);
    CHECK(err.find("cut short") != std::string::npos);
    // a huge header on a tiny file fails without allocating the picture
    CHECK(!dds::decode(ddsFile(16384, 16384, 4, "DXT5", 0, nullptr, bc1), keep) && keep.rgba.empty());
    CHECK(!dds::decode(ddsFile(4, 4, 4, "DX10", 0, nullptr, ""), keep));  // DX10 header missing
    CHECK(!dds::decode("DDS short", keep) && !dds::decode(std::string(200, 'x'), keep));
}

// name tables of older app versions: retired names follow the game, names the user typed stay, acts get the
// baked order
static void testRetiredNames() {
    AreaTable base, mine;
    base.parse("G1 = Act 1\nG5 = Act 5\nG6 = Act 6\n");
    mine.parse("G1 = My Act One\nC_G1 = Act 1 (Cruel)\nG5 = unknown\nG6 = Interlude\n");
    mine.mergeFrom(base);
    CHECK(replaceRetired(mine, base, {{"G6", "Interlude"}}));
    CHECK(mine.name("G6") == "Act 6" && mine.name("G1") == "My Act One" && mine.name("G5") == "Act 5");
    CHECK(followBakedOrder(mine, base));
    CHECK(mine.entries()[0].first == "G1" && mine.entries()[1].first == "G5" && mine.entries()[2].first == "G6" &&
          mine.entries()[3].first == "C_G1");
    CHECK(!followBakedOrder(mine, base) && !replaceRetired(mine, base, {{"G6", "Interlude"}}));

    AreaTable zb, zm;
    zb.parse("MapPlaza = Decay\nMapMezzanine = Decay\n");
    zm.parse("MapZ = Hand typed\nMapMezzanine = Mezzanine\nMapPlaza = Decay\n");
    CHECK(replaceRetired(zm, zb, {{"MapMezzanine", "Mezzanine"}}));
    CHECK(zm.name("MapMezzanine") == "Decay" && zm.entries()[0].first == "MapZ" && zm.entries()[1].first == "MapMezzanine");
    AreaTable typed;
    typed.parse("MapMezzanine = My name\n");
    CHECK(!replaceRetired(typed, zb, {{"MapMezzanine", "Mezzanine"}}) && typed.name("MapMezzanine") == "My name");
}

// the start-up replay may reuse a stored tick; live reading never adds time twice and never from the future
static void testReplayAndOldSaves() {
    loadTables();
    Tracker t;
    uint32_t tick = 500000;
    enter(t, tick, "G1_1", 1, 3, "The Riverbank");
    tick += 60000;
    enter(t, tick, "G1_town", 15, 1, "Clearfell Encampment");
    std::string saved = t.serialize();
    Tracker r;  // the app restarts and replays the log from the zone change
    r.deserialize(saved);
    r.replaying = true;
    uint32_t back = 500000;
    enter(r, back, "G1_1", 1, 3, "The Riverbank");  // a line the stored zone already counted
    r.replaying = false;
    CHECK(r.zones.size() == 2 && r.zones[0].entries == 1);
    CHECK(r.zones[0].activeMs >= 60000 && r.zones[0].activeMs < 70000);

    // after a PC restart (ticks start again from small values) a zone left before it is closed, not resumed
    Tracker p;
    tick = 3u * 3600 * 1000;
    enter(p, tick, "G1_1", 1, 3, "The Riverbank");
    tick += 60000;
    enter(p, tick, "G1_town", 15, 1, "Clearfell Encampment");
    uint32_t boot = 600000;
    enter(p, boot, "G1_1", 1, 3, "The Riverbank");
    CHECK(p.zones[0].closed && p.zones.size() == 3);

    // a campaign saved by an older version: 3-field CAMPAIGN record, no start date
    Tracker o;
    o.deserialize("POE2MAPSTAT\t2\nCAMPAIGN\t10:00:00\t0\n");
    CHECK(o.campaignStartTime == "10:00:00" && o.campaignStartDate.empty());
    Tracker c;
    c.resetCampaign(1000, "11:00:00", "2026/12/11");
    Tracker d;
    d.replaceCampaign(c);
    CHECK(d.campaignStartDate == "2026/12/11");
}

// the campaign presets: one block per zone (no second plain block), every zone with monster data has exactly one
// Damage and one Defence note, icons parse with (op) on either side
static void testPresetNotes() {
    for (const char* f : {"download/StepsPresets/Campaign - Acts 1-6.yaml"}) {
        std::istringstream in(readFile(f));
        std::set<std::string> zones;
        std::string zone, l;
        int dmg = 0, def = 0;
        bool dup = false, bad = false;
        auto close = [&] {
            if (!zone.empty() && (dmg > 1 || def > 1 || dmg != def)) bad = true, printf("  %s: notes of %s\n", f, zone.c_str());
        };
        while (std::getline(in, l)) {
            if (!l.empty() && l[0] != ' ' && l[0] != '#' && l[0] != '+') {
                close();
                zone = l, dmg = def = 0;
                if (l.find("->") == std::string::npos && !zones.insert(l).second) dup = true, printf("  %s: %s twice\n", f, l.c_str());
            }
            if (l.rfind("    Damage: ", 0) == 0) ++dmg;
            if (l.rfind("    Defence: ", 0) == 0) ++def;
        }
        close();
        CHECK(!dup && !bad);
    }
    std::string a = "(op) [Art/x.dds] Buy", b = "[Art/x.dds] (op) Buy";
    auto da = steps::parseDoc("Clearfell\n  " + a + "\n  " + b + "\n");
    CHECK(da.steps.size() == 2 && da.steps[0].optional && da.steps[0].icon == "Art/x.dds" && da.steps[0].text == "Buy");
    CHECK(da.steps[1].optional && da.steps[1].icon == "Art/x.dds" && da.steps[1].text == "Buy");
}

// areas the game dropped (Interludes, maps off the atlas) are known; the current ones are not; the shared layout
// folders hold no dropped map
static void testRetiredAreas() {
    for (const char* id : {"P1_1", "P3_Town", "MapArroyo", "MapLeaguePortal"}) CHECK(isRetiredArea(id));
    for (const char* id : {"G1_1", "G6_1", "C_G1_2", "MapDecay", "MapAugury", "", "Z"}) CHECK(!isRetiredArea(id));
    std::set<std::string> live, dropped;
    for (auto& [id, n] : zoneTable().entries()) (isRetiredArea(id) ? dropped : live).insert(n);
    for (auto& e : fs::directory_iterator("download/Layouts/Maps")) {
        std::string n = e.path().filename().string();
        bool gone = dropped.count(n) && !live.count(n);
        if (gone) printf("  Layouts/Maps/%s: not in the game\n", n.c_str());
        CHECK(!gone);
    }
    CHECK(!fs::exists("download/Layouts/Interlude 1"));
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
    testRetiredAreas();
    testTrackerMaps();
    testTrackerCampaign();
    testFixes();
    testDds();
    testRetiredNames();
    testReplayAndOldSaves();
    testPresetNotes();
    printf("%d passed, %d failed\n", gPass, gFail);
    return gFail ? 1 : 0;
}
