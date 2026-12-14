#include <cstdio>
#include <ctime>
#include <unity.h>
#include "permission_engine/PermissionEngine.h"

using namespace proxlox;

static void check(const char* name, bool condition) {
    TEST_ASSERT_TRUE_MESSAGE(condition, name);
}

static void setupEngine(PermissionEngine& engine) {
    Group adminGrp;
    adminGrp.uuid = "g-admin-000";
    adminGrp.name = "Administrador";
    adminGrp.rank = 0;
    adminGrp.roles.push_back({ "root", 0, PERM_ALL, {} });
    check("addGroup Administrador", engine.addGroup(adminGrp));
    check("reject duplicate group UUID", !engine.addGroup(adminGrp));
    check("reject empty group UUID", !engine.addGroup(Group{}));

    Group labGrp;
    labGrp.uuid = "g-lab-002";
    labGrp.name = "Laboratory";
    labGrp.rank = 2;
    labGrp.defaultChronoPie = {
        "chrono-lab-default",
        "America/Sao_Paulo",
        {
            makeChronoPeriod("lab-weekday", DAY_WEEKDAYS, "08:00", "18:00", PERM_DOOR_OPEN),
            makeChronoPeriod("lab-midday-lock", DAY_WEEKDAYS, "12:00", "14:00", PERM_DOOR_LOCK),
            makeChronoPeriod("lab-sat-maint", DAY_SAT, "09:00", "12:00",
                             PERM_DOOR_OPEN | PERM_SYS_CONFIG)
        }
    };
    labGrp.roles.push_back({
        "manager", 0,
        PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_USERS_CREATE |
        PERM_CREDS_CREATE | PERM_SYS_CONFIG | PERM_LOGS_VIEW,
        {
            "chrono-lab-manager",
            "America/Sao_Paulo",
            {
                makeChronoPeriod("lab-mgr-extended", DAY_WEEKDAYS, "07:00", "22:00",
                                 PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_SYS_CONFIG | PERM_LOGS_VIEW)
            }
        }
    });
    labGrp.roles.push_back({ "member", 2, PERM_DOOR_OPEN, {} });
    check("addGroup Laboratory", engine.addGroup(labGrp));
    check("reject duplicate role in Laboratory",
          !engine.addRoleToGroup("g-lab-002", { "member", 2, PERM_NONE, {} }));

    Group gamingGrp;
    gamingGrp.uuid = "g-gaming-005";
    gamingGrp.name = "Gaming";
    gamingGrp.rank = 5;
    gamingGrp.defaultChronoPie = {
        "chrono-gaming-default",
        "America/Sao_Paulo",
        {
            makeChronoPeriod("gaming-weekday", DAY_WEEKDAYS, "09:00", "14:00", PERM_DOOR_OPEN),
            makeChronoPeriod("gaming-weekend", DAY_WEEKEND, "10:00", "18:00",
                             PERM_DOOR_OPEN | PERM_DOOR_LOCK)
        }
    };
    gamingGrp.roles.push_back({ "manager", 0, PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_LOGS_VIEW, {} });
    gamingGrp.roles.push_back({ "member", 2, PERM_DOOR_OPEN, {} });
    check("addGroup Gaming", engine.addGroup(gamingGrp));

    // Group with no Chrono-Pie configured (tests Zero-Trust default deny)
    Group unschedGrp;
    unschedGrp.uuid = "g-unsched-009";
    unschedGrp.name = "Unscheduled";
    unschedGrp.rank = 9;
    unschedGrp.roles.push_back({ "member", 1, PERM_DOOR_OPEN, {} });
    check("addGroup Unscheduled", engine.addGroup(unschedGrp));

    // Users
    User rootUser{ "u-root-001", "root.admin", false, {} };
    check("addUser root", engine.addUser(rootUser));
    check("assign root to Administrador",
          engine.assignUserToGroup("u-root-001", "g-admin-000", "root"));

    User jao{ "u-jao-002", "jao.silva", false, {} };
    check("addUser jao", engine.addUser(jao));
    check("assign jao to Lab member",
          engine.assignUserToGroup("u-jao-002", "g-lab-002", "member"));
    check("grant door.lock to jao in Lab",
          engine.grantInGroup("u-jao-002", "g-lab-002", PERM_DOOR_LOCK));
    check("assign jao to Gaming manager",
          engine.assignUserToGroup("u-jao-002", "g-gaming-005", "manager"));
    check("deny logs.view to jao in Gaming",
          engine.denyInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));

    ChronoPie jaoGamingPie;
    jaoGamingPie.id = "chrono-jao-gaming-override";
    jaoGamingPie.periods.push_back(
        makeChronoPeriod("gaming-night-shift", DAY_WEEKDAYS, "18:00", "21:00",
                         PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_LOGS_VIEW)
    );
    check("set jao individual Chrono-Pie in Gaming",
          engine.setMembershipChronoPie("u-jao-002", "g-gaming-005", jaoGamingPie));

    User guest{ "u-guest-003", "guest.temp", false, {} };
    check("addUser guest", engine.addUser(guest));
    check("assign guest to Gaming member",
          engine.assignUserToGroup("u-guest-003", "g-gaming-005", "member"));
    check("assign guest to Unscheduled member",
          engine.assignUserToGroup("u-guest-003", "g-unsched-009", "member"));
    check("reject assigning unknown role",
          !engine.assignUserToGroup("u-guest-003", "g-lab-002", "nonexistent"));

    User maria{ "u-labmgr-004", "maria.lab", false, {} };
    check("addUser maria", engine.addUser(maria));
    check("assign maria to Lab manager",
          engine.assignUserToGroup("u-labmgr-004", "g-lab-002", "manager"));
}

static void testHelpers() {
    check("parsePermission door.open", parsePermission("door.open") == PERM_DOOR_OPEN);
    check("parsePermission logs.view", parsePermission("logs.view") == PERM_LOGS_VIEW);
    check("parsePermission unknown", parsePermission("fake.perm") == PERM_NONE);
    check("permissionToString door.lock",
          String(permissionToString(PERM_DOOR_LOCK)) == "door.lock");
    check("maskToString combined",
          maskToString(PERM_DOOR_OPEN | PERM_DOOR_LOCK) == "door.open, door.lock");

    check("parseWeekday mon/Monday",
          parseWeekday("mon") == DAY_MON && parseWeekday("Monday") == DAY_MON);
    check("parseWeekday invalid", parseWeekday("funday") == DAY_NONE);
    check("parseHHMM 00:00", parseHHMM("00:00") == 0);
    check("parseHHMM 14:30", parseHHMM("14:30") == 870);
    check("parseHHMM 24:00", parseHHMM("24:00") == 1440);
    check("parseHHMM invalid 24:01", parseHHMM("24:01") == -1);
    check("parseHHMM invalid 9:00", parseHHMM("9:00") == -1);

    struct tm sampleTm{};
    sampleTm.tm_wday = 3;  // Wednesday
    sampleTm.tm_hour = 10;
    sampleTm.tm_min = 45;
    const ChronoPoint validPt = chronoPointFromTm(sampleTm, true);
    const ChronoPoint invalidPt = chronoPointFromTm(sampleTm, false);
    check("chronoPointFromTm valid",
          validPt.valid && validPt.weekday == 3 && validPt.minuteOfDay == 645);
    check("chronoPointFromTm invalid", !invalidPt.valid);
}

static void testScopesAndGroups(PermissionEngine& engine) {
    check("jao Lab inherited door.open",
          engine.hasPermissionInGroup("u-jao-002", "g-lab-002", PERM_DOOR_OPEN));
    check("jao Lab does NOT inherit system.configure",
          !engine.hasPermissionInGroup("u-jao-002", "g-lab-002", PERM_SYS_CONFIG));
    check("jao Lab scoped grant door.lock",
          engine.hasPermissionInGroup("u-jao-002", "g-lab-002", PERM_DOOR_LOCK));
    check("guest Gaming does NOT get jao Lab grant",
          !engine.hasPermissionInGroup("u-guest-003", "g-gaming-005", PERM_DOOR_LOCK));
    check("jao Gaming manager scoped deny logs.view",
          !engine.hasPermissionInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));
    check("jao Gaming manager retains door.lock",
          engine.hasPermissionInGroup("u-jao-002", "g-gaming-005", PERM_DOOR_LOCK));
    check("guest out-of-scope in Lab denied",
          !engine.hasPermissionInGroup("u-guest-003", "g-lab-002", PERM_DOOR_OPEN));
    check("root bypasses in Lab for groups.manage",
          engine.hasPermissionInGroup("u-root-001", "g-lab-002", PERM_GROUPS_MANAGE));

    // Grant clears prior deny on same bit, and clearOverrides resets
    check("grantInGroup clears prior deny on logs.view",
          engine.grantInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));
    check("jao Gaming logs.view now allowed",
          engine.hasPermissionInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));
    check("denyInGroup re-applies deny on logs.view",
          engine.denyInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));
    check("jao Gaming logs.view denied again",
          !engine.hasPermissionInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW));
}

static void testChronoPie(PermissionEngine& engine) {
    const ChronoPoint mon0859 = makeChronoPoint(1, 8, 59);
    const ChronoPoint mon0900 = makeChronoPoint(1, 9, 0);
    const ChronoPoint mon1230 = makeChronoPoint(1, 12, 30);
    const ChronoPoint mon1359 = makeChronoPoint(1, 13, 59);
    const ChronoPoint mon1400 = makeChronoPoint(1, 14, 0);
    const ChronoPoint mon1500 = makeChronoPoint(1, 15, 0);
    const ChronoPoint mon1930 = makeChronoPoint(1, 19, 30);
    const ChronoPoint sat1030 = makeChronoPoint(6, 10, 30);
    const ChronoPoint coldBoot = makeChronoPoint(1, 10, 0, false);

    // Cold boot fail-safe
    check("cold boot denies guest Gaming",
          !engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, coldBoot));
    check("cold boot allows root Lab",
          engine.hasPermissionInGroupAt("u-root-001", "g-lab-002", PERM_DOOR_OPEN, coldBoot));

    // Zero-Trust unscheduled group
    check("unscheduled group denies guest even when RTC valid",
          !engine.hasPermissionInGroupAt("u-guest-003", "g-unsched-009", PERM_DOOR_OPEN, mon1230));

    // Gaming window [09:00, 14:00)
    check("Gaming 08:59 (before start) denied",
          !engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon0859));
    check("Gaming 09:00 (inclusive start) allowed",
          engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon0900));
    check("Gaming 13:59 allowed",
          engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon1359));
    check("Gaming 14:00 (exclusive end / overstay) denied",
          !engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon1400));

    // Weekend window
    check("Gaming Saturday 10:30 allows door.open",
          engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, sat1030));
    check("Gaming Saturday 10:30 static member lacks door.lock",
          !engine.hasPermissionInGroupAt("u-guest-003", "g-gaming-005", PERM_DOOR_LOCK, sat1030));

    // Overlapping periods in Lab (08-18 open + 12-14 lock)
    check("jao Lab 09:00 door.lock denied",
          !engine.hasPermissionInGroupAt("u-jao-002", "g-lab-002", PERM_DOOR_LOCK, mon0900));
    check("jao Lab 12:30 overlap grants door.open + door.lock",
          engine.hasPermissionInGroupAt("u-jao-002", "g-lab-002",
                                        PERM_DOOR_OPEN | PERM_DOOR_LOCK, mon1230));

    // Tier 2 Role Chrono-Pie (maria manager 07:00-22:00)
    check("maria Lab manager 19:30 door.open allowed",
          engine.hasPermissionInGroupAt("u-labmgr-004", "g-lab-002", PERM_DOOR_OPEN, mon1930));
    check("maria Lab manager 19:30 users.create denied (not in period)",
          !engine.hasPermissionInGroupAt("u-labmgr-004", "g-lab-002", PERM_USERS_CREATE, mon1930));

    // Tier 1 Individual override (jao Gaming 18:00-21:00 replaces 09:00-14:00)
    check("jao Gaming 12:30 denied (override replaces group default)",
          !engine.hasPermissionInGroupAt("u-jao-002", "g-gaming-005", PERM_DOOR_OPEN, mon1230));
    check("jao Gaming 19:30 door.lock allowed via override",
          engine.hasPermissionInGroupAt("u-jao-002", "g-gaming-005", PERM_DOOR_LOCK, mon1930));
    check("jao Gaming 19:30 static deny beats override for logs.view",
          !engine.hasPermissionInGroupAt("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW, mon1930));

    // Association Separation across multiple groups
    String matchedGroup;
    const bool anyAllowed = engine.hasPermissionAnyGroupAt("u-jao-002", PERM_DOOR_OPEN,
                                                           mon1500, &matchedGroup);
    check("Association Separation 15:00 -> allowed via g-lab-002",
          anyAllowed && matchedGroup == "g-lab-002");

    // Global suspension overrides everything (even root & PERM_NONE)
    engine.setUserSuspended("u-root-001", true);
    check("suspended root denied static PERM_NONE",
          !engine.hasPermissionInGroup("u-root-001", "g-lab-002", PERM_NONE));
    check("suspended root denied temporal door.open",
          !engine.hasPermissionInGroupAt("u-root-001", "g-lab-002", PERM_DOOR_OPEN, mon0900));
    check("suspended root denied any-group check",
          !engine.hasPermissionAnyGroupAt("u-root-001", PERM_DOOR_OPEN, mon0900));
}

void setUp() {}
void tearDown() {}

static void run_helpers_suite() {
    testHelpers();
}

static void run_scopes_and_groups_suite() {
    PermissionEngine engine;
    setupEngine(engine);
    testScopesAndGroups(engine);
}

static void run_chrono_pie_suite() {
    PermissionEngine engine;
    setupEngine(engine);
    testChronoPie(engine);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(run_helpers_suite);
    RUN_TEST(run_scopes_and_groups_suite);
    RUN_TEST(run_chrono_pie_suite);
    return UNITY_END();
}
