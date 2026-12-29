#include "acutest.h"

#include "stars_test.h"

// test_generate_one_turn checks the turn-test plumbing: create a game, load
// its host file, generate a turn, and load the result.
static void test_generate_one_turn(void) {
    char        szDir[MAX_PATH];
    const char *rgszAi[] = {"#1 4"};

    TEST_ASSERT(FStarsTestInit());
    TEST_ASSERT(FStarsTestDir("generate_one_turn", szDir, sizeof(szDir)));
    TEST_ASSERT(FStarsTestNewGame(szDir, 12345, rgszAi, 1));

    TEST_ASSERT(FStarsTestLoadHost());
    TEST_CHECK_(game.turn == 0, "turn %d", game.turn);
    TEST_CHECK_(game.cPlayer == 2, "players %d", game.cPlayer);
    TEST_CHECK(cPlanet > 0);

    TEST_ASSERT(FStarsTestGenerate());
    TEST_ASSERT(FStarsTestLoadHost());
    TEST_CHECK_(game.turn == 1, "turn %d", game.turn);
}

// FReadFile reads up to cbMax bytes of szFile into rgb and returns the count
// in *pcb.
static int16_t FReadFile(const char *szFile, uint8_t *rgb, size_t cbMax, size_t *pcb) {
    FILE *fp;

    fp = fopen(szFile, "rb");
    if (fp == NULL)
        return FALSE;
    *pcb = fread(rgb, 1, cbMax, fp);
    fclose(fp);
    return TRUE;
}

// When a player submits no turn, generation keeps a backup of the turn file
// the player last received. The copy's arguments were reversed (backup to
// live file, after the backup had been removed), so no backup was kept.
static void test_generate_backs_up_unsubmitted_turn(void) {
    char    szDir[MAX_PATH];
    char    szFile[MAX_PATH];
    uint8_t rgbBefore[16384];
    uint8_t rgbBackup[16384];
    size_t  cbBefore;
    size_t  cbBackup;

    TEST_ASSERT(FStarsTestInit());
    TEST_ASSERT(FStarsTestDir("generate_backs_up_unsubmitted_turn", szDir, sizeof(szDir)));
    TEST_ASSERT(FStarsTestNewGame(szDir, 12345, NULL, 0));
    snprintf(szFile, sizeof(szFile), "%s%sgame.m1", szDir, szDirSep);
    TEST_ASSERT(FReadFile(szFile, rgbBefore, sizeof(rgbBefore), &cbBefore));

    TEST_ASSERT(FStarsTestGenerate());
    snprintf(szFile, sizeof(szFile), "%s%sbackup%sgame.m1", szDir, szDirSep, szDirSep);
    TEST_ASSERT_(FReadFile(szFile, rgbBackup, sizeof(rgbBackup), &cbBackup), "no %s", szFile);
    TEST_CHECK(cbBackup == cbBefore && memcmp(rgbBackup, rgbBefore, cbBefore) == 0);
}

// SetFleetDest gives a fleet at a planet one waypoint at warp 9: toward
// another fleet when lpflTarget is set, otherwise to a point dx ly east.
static void SetFleetDest(FLEET *lpfl, FLEET *lpflTarget, int16_t dx) {
    ORDER *lpord;

    lpfl->rgwtMin[4] = LGetFleetStat(lpfl, 1);
    lpfl->cord = 2;
    lpfl->lpplord->iordMac = 2;
    lpord = &lpfl->lpplord->rgord[1];
    memset(lpord, 0, sizeof(ORDER));
    lpord->iWarp = 9;
    lpord->fValidTask = TRUE;
    lpord->grTask = grTaskNone;
    if (lpflTarget) {
        lpord->grobj = grobjFleet;
        lpord->id = lpflTarget->id;
        lpord->pt = lpflTarget->pt;
    } else {
        lpord->grobj = grobjOther;
        lpord->id = idPlanetDeepSpace;
        lpord->pt.x = lpfl->pt.x + dx;
        lpord->pt.y = lpfl->pt.y;
    }
}

// "Stuck" pursuit: A chases B, which chases C. When A caught up with B,
// MoveFleets marked B done although it hadn't finished its own pursuit, so
// B stopped where A caught it.
static void test_MoveFleets_caught_pursuer_keeps_moving(void) {
    char    szDir[MAX_PATH];
    PLANET *lppl;
    FLEET  *lpflA;
    FLEET  *lpflB;
    FLEET  *lpflC;
    POINT16 ptStart;
    int16_t ish;
    int16_t rgid[3];

    TEST_ASSERT(FStarsTestInit());
    TEST_ASSERT(FStarsTestDir("MoveFleets_stuck", szDir, sizeof(szDir)));
    TEST_ASSERT(FStarsTestNewGame(szDir, 12345, NULL, 0));
    TEST_ASSERT(FStarsTestLoadHost());
    lppl = LpplStarsTestHomeworld(0);
    TEST_ASSERT(lppl != NULL);
    for (ish = 0; ish < 16 && rglpshdef[0][ish].fFree; ish++) {
    }
    TEST_ASSERT(ish < 16);
    // Fleets move in fleet order, so A goes before B and B before C.
    rgid[0] = LpflStarsTestAddFleet(0, lppl->id, ish, 1)->id;
    rgid[1] = LpflStarsTestAddFleet(0, lppl->id, ish, 1)->id;
    rgid[2] = LpflStarsTestAddFleet(0, lppl->id, ish, 1)->id;
    lpflA = LpflFromId(rgid[0]);
    lpflB = LpflFromId(rgid[1]);
    lpflC = LpflFromId(rgid[2]);
    ptStart = lpflC->pt;
    SetFleetDest(lpflC, NULL, 200);
    SetFleetDest(lpflB, lpflC, 0);
    SetFleetDest(lpflA, lpflB, 0);

    MoveFleets();
    lpflA = LpflFromId(rgid[0]);
    lpflB = LpflFromId(rgid[1]);
    lpflC = LpflFromId(rgid[2]);
    TEST_ASSERT(lpflA != NULL && lpflB != NULL && lpflC != NULL);
    TEST_ASSERT_(lpflC->pt.x > ptStart.x + 20, "C moved %d ly", lpflC->pt.x - ptStart.x);
    TEST_CHECK_(lpflB->pt.x == lpflC->pt.x && lpflB->pt.y == lpflC->pt.y, "B stopped %d ly from the start", lpflB->pt.x - ptStart.x);
    TEST_CHECK_(lpflA->pt.x == lpflB->pt.x && lpflA->pt.y == lpflB->pt.y, "A stopped %d ly from the start", lpflA->pt.x - ptStart.x);
}

// East/West speed bump immunity (reported for 2.6j): a fleet at warp 9
// crossing another player's speed bump field should be stopped, whichever
// way it travels. With a 14% chance per light-year, 80 light-years inside
// the field all but guarantee a hit.
static void test_FTravelThroughMineFields_speed_bump_any_direction(void) {
    char                 szDir[MAX_PATH];
    const char          *rgszAi[] = {"#1 4"};
    static const int16_t rgdxy[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    PLANET              *lppl;
    FLEET               *lpfl;
    THING               *lpth;
    POINT16              pt;
    int16_t              ish;
    int16_t              idir;
    int16_t              dTravel;

    for (idir = 0; idir < 4; idir++) {
        TEST_CASE_("direction %d,%d", rgdxy[idir][0], rgdxy[idir][1]);
        TEST_ASSERT(FStarsTestInit());
        TEST_ASSERT(FStarsTestDir("FTravelThroughMineFields_speed_bump", szDir, sizeof(szDir)));
        TEST_ASSERT(FStarsTestNewGame(szDir, 12345, rgszAi, 1));
        TEST_ASSERT(FStarsTestLoadHost());
        lppl = LpplStarsTestHomeworld(0);
        TEST_ASSERT(lppl != NULL);
        for (ish = 0; ish < 16 && rglpshdef[0][ish].fFree; ish++) {
        }
        TEST_ASSERT(ish < 16);
        lpfl = LpflStarsTestAddFleet(0, lppl->id, ish, 1);
        pt = lpfl->pt;
        SetFleetDest(lpfl, NULL, 0);
        lpfl->lpplord->rgord[1].pt.x = pt.x + 81 * rgdxy[idir][0];
        lpfl->lpplord->rgord[1].pt.y = pt.y + 81 * rgdxy[idir][1];
        lpth = LpthNew(1, ithMinefield);
        lpth->pt.x = pt.x + 40 * rgdxy[idir][0];
        lpth->pt.y = pt.y + 40 * rgdxy[idir][1];
        lpth->thm.cMines = 10000;
        lpth->thm.iType = mineSpeedBump;
        lpth->thm.grbitPlr = 1 << 1;

        dTravel = 81;
        TEST_CHECK_(!FTravelThroughMineFields(lpfl, &dTravel, NULL), "the fleet crossed the field");
        TEST_CHECK_(dTravel < 81, "the fleet travelled %d ly", dTravel);
    }
}

// A mine hit that kills some of a fleet's ships drops their share of the
// cargo as salvage. The original salvaged the survivors' minerals instead,
// and the dead ships' share was lost.
static void test_FTravelThroughMineFields_salvage_dead_ships_cargo(void) {
    char        szDir[MAX_PATH];
    const char *rgszAi[] = {"#1 4"};
    PLANET     *lppl;
    FLEET      *lpfl;
    THING      *lpth;
    THING      *lpthMac;
    POINT16     pt;
    int32_t     rgwtSalvage[3];
    int16_t     ish;
    int16_t     ishTough;
    int16_t     pctHit;
    int16_t     i;
    int16_t     dTravel;

    TEST_ASSERT(FStarsTestInit());
    TEST_ASSERT(FStarsTestDir("FTravelThroughMineFields_salvage", szDir, sizeof(szDir)));
    TEST_ASSERT(FStarsTestNewGame(szDir, 12345, rgszAi, 1));
    TEST_ASSERT(FStarsTestLoadHost());
    lppl = LpplStarsTestHomeworld(0);
    TEST_ASSERT(lppl != NULL);
    for (ish = 0; ish < 16 && (rglpshdef[0][ish].fFree || WtMaxShdefStat(&rglpshdef[0][ish], 2) == 0); ish++) {
    }
    for (ishTough = ish + 1; ishTough < 16 && !rglpshdef[0][ishTough].fFree; ishTough++) {
    }
    TEST_ASSERT(ishTough < 16);
    // Two freighters of equal capacity; the second design survives the hit.
    rglpshdef[0][ishTough] = rglpshdef[0][ish];
    rglpshdef[0][ishTough].ishdef = ishTough;
    rglpshdef[0][ishTough].hul.dp = 30000;
    lpfl = LpflStarsTestAddFleet(0, lppl->id, ish, 1);
    lpfl->rgcsh[ishTough] = 1;
    rglpshdef[0][ishTough].cExist = 1;
    pt = lpfl->pt;
    SetFleetDest(lpfl, NULL, 81);
    for (i = 0; i < 3; i++) {
        lpfl->rgwtMin[i] = 20;
    }
    lpth = LpthNew(1, ithMinefield);
    // The fleet enters the field at 50 ly, in deep space: DropSalvage drops
    // nothing on a planet.
    lpth->pt.x = pt.x + 150;
    lpth->pt.y = pt.y;
    lpth->thm.cMines = 10000;
    lpth->thm.iType = mineHeavy;
    lpth->thm.grbitPlr = 1 << 1;

    // Make the first light-year inside the field a certain hit.
    pctHit = rgpctMineHit[mineHeavy];
    rgpctMineHit[mineHeavy] = 1000;
    dTravel = 81;
    FTravelThroughMineFields(lpfl, &dTravel, NULL);
    rgpctMineHit[mineHeavy] = pctHit;
    TEST_ASSERT_(lpfl->rgcsh[ish] == 0 && lpfl->rgcsh[ishTough] == 1 && !lpfl->fDead, "ships left %d and %d", lpfl->rgcsh[ish],
                 lpfl->rgcsh[ishTough]);
    for (i = 0; i < 3; i++) {
        rgwtSalvage[i] = 0;
    }
    lpthMac = lpThings + cThing;
    for (lpth = lpThings; lpth < lpthMac; lpth++) {
        if (lpth->ith == ithMineralPacket && lpth->iplr == 0 && lpth->thp.iWarp == 0) {
            for (i = 0; i < 3; i++) {
                rgwtSalvage[i] += lpth->thp.rgwtMin[i];
            }
        }
    }
    for (i = 0; i < 3; i++) {
        TEST_CHECK_(lpfl->rgwtMin[i] == 10, "mineral %d: survivor kept %d kT", i, lpfl->rgwtMin[i]);
        TEST_CHECK_(rgwtSalvage[i] == 10, "mineral %d: salvage holds %d kT", i, rgwtSalvage[i]);
    }
}

TEST_LIST = {{"generate one turn", test_generate_one_turn},
             {"generate backs up an unsubmitted turn", test_generate_backs_up_unsubmitted_turn},
             {"MoveFleets caught pursuer keeps moving", test_MoveFleets_caught_pursuer_keeps_moving},
             {"FTravelThroughMineFields speed bump stops a fleet any direction", test_FTravelThroughMineFields_speed_bump_any_direction},
             {"FTravelThroughMineFields salvages the dead ships' cargo", test_FTravelThroughMineFields_salvage_dead_ships_cargo},
             {NULL, NULL}};
