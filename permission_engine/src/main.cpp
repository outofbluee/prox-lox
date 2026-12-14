#include <Arduino.h>
#include "permission_engine/PermissionEngine.h"
#include "storage/LittleFsBackend.h"

using namespace proxlox;

static LittleFsBackend fsBackend;
static PermissionEngine engine(fsBackend);
static int testsPassed = 0;
static int testsFailed = 0;

static void recordResult(const char* label, bool expected, bool actual) {
    const bool ok = (actual == expected);
    if (ok) {
        testsPassed++;
    } else {
        testsFailed++;
    }

    Serial.printf("[%s] %-58s | expected=%s actual=%s\n",
                  ok ? "PASS" : "FAIL",
                  label,
                  expected ? "ALLOW" : "DENY",
                  actual ? "ALLOW" : "DENY");
}

static void assertCheck(const char* label,
                        const String& userUuid,
                        const String& groupUuid,
                        PermissionMask perm,
                        bool expected) {
    const bool actual = engine.hasPermissionInGroup(userUuid, groupUuid, perm);
    recordResult(label, expected, actual);
}

static void assertChronoCheck(const char* label,
                              const String& userUuid,
                              const String& groupUuid,
                              PermissionMask perm,
                              const ChronoPoint& now,
                              bool expected) {
    const bool actual = engine.hasPermissionInGroupAt(userUuid, groupUuid, perm, now);
    recordResult(label, expected, actual);
}

static void assertChronoAnyCheck(const char* label,
                                 const String& userUuid,
                                 PermissionMask perm,
                                 const ChronoPoint& now,
                                 bool expected,
                                 const char* expectedGroup = nullptr) {
    String matchedGroup;
    bool actual = engine.hasPermissionAnyGroupAt(userUuid, perm, now, &matchedGroup);
    if (expected && expectedGroup != nullptr && actual) {
        actual = (matchedGroup == expectedGroup);
    }
    recordResult(label, expected, actual);
}

static void seedTestData() {
    // 1. Groups & Roles
    Group adminGrp;
    adminGrp.uuid = "g-admin-000";
    adminGrp.name = "Administrador";
    adminGrp.rank = 0;
    adminGrp.roles.push_back({ "root", 0, PERM_ALL, {} });
    engine.addGroup(adminGrp);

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
    engine.addGroup(labGrp);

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
    gamingGrp.roles.push_back({
        "manager", 0,
        PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_LOGS_VIEW, {}
    });
    gamingGrp.roles.push_back({ "member", 2, PERM_DOOR_OPEN, {} });
    engine.addGroup(gamingGrp);

    // 2. Users
    User rootUser;
    rootUser.uuid = "u-root-001";
    rootUser.name = "root.admin";
    engine.addUser(rootUser);
    engine.assignUserToGroup("u-root-001", "g-admin-000", "root");

    User jao;
    jao.uuid = "u-jao-002";
    jao.name = "jao.silva";
    engine.addUser(jao);
    engine.assignUserToGroup("u-jao-002", "g-lab-002", "member");
    engine.grantInGroup("u-jao-002", "g-lab-002", PERM_DOOR_LOCK);

    engine.assignUserToGroup("u-jao-002", "g-gaming-005", "manager");
    engine.denyInGroup("u-jao-002", "g-gaming-005", PERM_LOGS_VIEW);

    // Tier 1 individual Chrono-Pie override only in Gaming (does not affect Lab)
    ChronoPie jaoGamingPie;
    jaoGamingPie.id = "chrono-jao-gaming-override";
    jaoGamingPie.periods.push_back(
        makeChronoPeriod("gaming-night-shift", DAY_WEEKDAYS, "18:00", "21:00",
                         PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_LOGS_VIEW)
    );
    engine.setMembershipChronoPie("u-jao-002", "g-gaming-005", jaoGamingPie);

    User guest;
    guest.uuid = "u-guest-003";
    guest.name = "guest.temp";
    engine.addUser(guest);
    engine.assignUserToGroup("u-guest-003", "g-gaming-005", "member");

    User labMgr;
    labMgr.uuid = "u-labmgr-004";
    labMgr.name = "maria.lab";
    engine.addUser(labMgr);
    engine.assignUserToGroup("u-labmgr-004", "g-lab-002", "manager");
}

void setup() {
    Serial.begin(115200);
    delay(500);

    Serial.println("\n=== ProxLox PermissionEngine + Chrono-Pie Test Harness ===");
    seedTestData();

    // --- Part A: Static Scoped Role & Override Checks ---
    assertCheck("jao (Lab member) -> door.open",
                "u-jao-002", "g-lab-002", PERM_DOOR_OPEN, true);
    assertCheck("jao (Lab member) -> system.configure",
                "u-jao-002", "g-lab-002", PERM_SYS_CONFIG, false);
    assertCheck("jao (Lab member + grant door.lock) -> door.lock",
                "u-jao-002", "g-lab-002", PERM_DOOR_LOCK, true);
    assertCheck("guest (Gaming member) -> door.lock",
                "u-guest-003", "g-gaming-005", PERM_DOOR_LOCK, false);
    assertCheck("jao (Gaming manager - deny logs.view) -> logs.view",
                "u-jao-002", "g-gaming-005", PERM_LOGS_VIEW, false);
    assertCheck("jao (Gaming manager) -> door.lock",
                "u-jao-002", "g-gaming-005", PERM_DOOR_LOCK, true);
    assertCheck("guest in Lab (not a member) -> door.open",
                "u-guest-003", "g-lab-002", PERM_DOOR_OPEN, false);

    // --- Part B: Chrono-Pie Zero-Trust & Cold-Boot Checks ---
    const ChronoPoint mon0900 = makeChronoPoint(1, 9, 0);    // Monday 09:00
    const ChronoPoint mon1230 = makeChronoPoint(1, 12, 30);  // Monday 12:30
    const ChronoPoint mon1400 = makeChronoPoint(1, 14, 0);   // Monday 14:00 (Gaming end, exclusive)
    const ChronoPoint mon1500 = makeChronoPoint(1, 15, 0);   // Monday 15:00
    const ChronoPoint mon1930 = makeChronoPoint(1, 19, 30);  // Monday 19:30
    const ChronoPoint coldBoot = makeChronoPoint(1, 10, 0, false);

    assertChronoCheck("Cold boot (RTC invalid): guest Gaming -> door.open",
                      "u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, coldBoot, false);
    assertChronoCheck("Cold boot (RTC invalid): root.admin Lab -> door.open",
                      "u-root-001", "g-lab-002", PERM_DOOR_OPEN, coldBoot, true);

    // Gaming window: [09:00, 14:00)
    assertChronoCheck("Gaming 09:00 (inclusive start) -> door.open",
                      "u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon0900, true);
    assertChronoCheck("Gaming 14:00 (exclusive end / overstay) -> door.open",
                      "u-guest-003", "g-gaming-005", PERM_DOOR_OPEN, mon1400, false);

    // Overlapping periods in Lab: 08:00-18:00 (open) + 12:00-14:00 (lock)
    assertChronoCheck("jao Lab 09:00 (outside 12-14 lock window) -> door.lock",
                      "u-jao-002", "g-lab-002", PERM_DOOR_LOCK, mon0900, false);
    assertChronoCheck("jao Lab 12:30 (inside overlap) -> door.open + door.lock",
                      "u-jao-002", "g-lab-002", PERM_DOOR_OPEN | PERM_DOOR_LOCK, mon1230, true);

    // 3-Tier precedence: Role Chrono-Pie (maria.lab 07:00-22:00) vs Group Default
    assertChronoCheck("maria Lab manager 19:30 (role Chrono-Pie) -> door.open",
                      "u-labmgr-004", "g-lab-002", PERM_DOOR_OPEN, mon1930, true);
    assertChronoCheck("maria Lab manager 19:30 (not in pie) -> users.create",
                      "u-labmgr-004", "g-lab-002", PERM_USERS_CREATE, mon1930, false);

    // Tier 1 individual override in Gaming (18:00-21:00) + static deny(logs.view)
    assertChronoCheck("jao Gaming 12:30 (individual override replaces 09-14) -> open",
                      "u-jao-002", "g-gaming-005", PERM_DOOR_OPEN, mon1230, false);
    assertChronoCheck("jao Gaming 19:30 (individual override) -> door.lock",
                      "u-jao-002", "g-gaming-005", PERM_DOOR_LOCK, mon1930, true);
    assertChronoCheck("jao Gaming 19:30 (static deny beats pie) -> logs.view",
                      "u-jao-002", "g-gaming-005", PERM_LOGS_VIEW, mon1930, false);

    // Association Separation: at 15:00 jao's Gaming is closed, Lab is open
    assertChronoAnyCheck("jao multi-group 15:00 -> door.open via g-lab-002",
                         "u-jao-002", PERM_DOOR_OPEN, mon1500, true, "g-lab-002");

    // Root bypass + global suspension override
    assertCheck("root.admin in Lab -> groups.manage",
                "u-root-001", "g-lab-002", PERM_GROUPS_MANAGE, true);
    engine.setUserSuspended("u-root-001", true);
    assertChronoCheck("root.admin (suspended) Lab 09:00 -> door.open",
                      "u-root-001", "g-lab-002", PERM_DOOR_OPEN, mon0900, false);

    Serial.printf("\nResult: %d passed, %d failed\n", testsPassed, testsFailed);
}

void loop() {
    delay(1000);
}
