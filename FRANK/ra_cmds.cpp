/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Harness commands that act on the game itself (built into the game
 * target; FRANK/harness.cpp hands over what it does not know), for heavy
 * scenes that are the same every run:
 *   spawn N TYPE [enemy]   N units around the middle of the view, the
 *                          player's (or the enemy's); TYPE: mtank, htank,
 *                          ltank, v2, arty, apc, jeep, e1, e2, e3
 *   hunt                   every unit and soldier on the map attacks
 *   reveal                 the whole map seen by the player
 *   units                  how many of each side are alive
 *   noend [off]            the mission does not end on a win or a loss
 *   shake on|off           the screen jolts on big explosions (the game's
 *                          own effect; off by default: ScreenShake=yes in
 *                          [Options] of REDALERT.INI turns it on)
 */

#include "function.h"

#include <stdio.h>
#include <string.h>

static HousesType Enemy_House()
{
    for (int i = 0; i < Houses.Count(); i++) {
        HouseClass *h = Houses.Ptr(i);
        if (h && h != PlayerPtr && h->IsActive && !PlayerPtr->Is_Ally(h)) return h->Class->House;
    }
    return HOUSE_USSR;
}

static bool Unit_Type(const char *name, int &type, bool &infantry)
{
    static const struct {
        const char *name;
        int type;
        bool infantry;
    } types[] = {
        {"mtank", UNIT_MTANK, false}, {"htank", UNIT_HTANK, false}, {"ltank", UNIT_LTANK, false},
        {"v2", UNIT_V2_LAUNCHER, false}, {"arty", UNIT_ARTY, false}, {"apc", UNIT_APC, false},
        {"jeep", UNIT_JEEP, false}, {"e1", INFANTRY_E1, true}, {"e2", INFANTRY_E2, true}, {"e3", INFANTRY_E3, true},
    };
    for (auto &t : types)
        if (!strcmp(name, t.name)) {
            type = t.type;
            infantry = t.infantry;
            return true;
        }
    return false;
}

/* N of them in free cells spiralling out from the middle of the view */
static int Spawn(int n, int type, bool infantry, HousesType house)
{
    CELL centre = Coord_Cell(Map.TacticalCoord);
    int cx = Cell_X(centre) + Lepton_To_Cell(Map.TacLeptonWidth) / 2;
    int cy = Cell_Y(centre) + Lepton_To_Cell(Map.TacLeptonHeight) / 2;
    int made = 0;
    for (int r = 0; r <= 12 && made < n; r++)
        for (int dy = -r; dy <= r && made < n; dy++)
            for (int dx = -r; dx <= r && made < n; dx++) {
                if (dx > -r && dx < r && dy > -r && dy < r) continue; /* the ring only */
                CELL cell = XY_Cell(cx + dx, cy + dy);
                if (!Map.In_Radar(cell)) continue;
                if (!Map[cell].Is_Clear_To_Move(infantry ? SPEED_FOOT : SPEED_TRACK, false, false)) continue;
                TechnoClass *t = infantry ? (TechnoClass *)new InfantryClass((InfantryType)type, house)
                                          : (TechnoClass *)new UnitClass((UnitType)type, house);
                if (!t) return made;
                if (!t->Unlimbo(Cell_Coord(cell), DIR_N)) {
                    delete t;
                    continue;
                }
                t->Assign_Mission(MISSION_HUNT);
                made++;
            }
    return made;
}

bool Frank_No_End; /* read by RA/conquer.cpp Main_Loop */
bool Frank_Screen_Shake; /* RA/conquer.cpp Shake_The_Screen; RA/options.cpp */

int Frank_Game_Command(const char *line)
{
    char name[16] = "", side[16] = "";
    int n = 0;
    if (sscanf(line, "spawn %d %15s %15s", &n, name, side) >= 2) {
        int type;
        bool infantry;
        if (!PlayerPtr || !Unit_Type(name, type, infantry)) {
            printf("ERR spawn %s\n", name);
            return 1;
        }
        HousesType house = !strcmp(side, "enemy") ? Enemy_House() : PlayerPtr->Class->House;
        printf("OK spawn %d\n", Spawn(n, type, infantry, house));
        return 1;
    }
    if (!strcmp(line, "hunt")) {
        int k = 0;
        for (int i = 0; i < Units.Count(); i++, k++) Units.Ptr(i)->Assign_Mission(MISSION_HUNT);
        for (int i = 0; i < Infantry.Count(); i++, k++) Infantry.Ptr(i)->Assign_Mission(MISSION_HUNT);
        printf("OK hunt %d\n", k);
        return 1;
    }
    if (!strcmp(line, "reveal")) {
        if (!PlayerPtr) return 1;
        for (CELL c = 0; c < MAP_CELL_TOTAL; c++)
            if (Map.In_Radar(c)) Map.Map_Cell(c, PlayerPtr);
        Map.Flag_To_Redraw(true);
        printf("OK reveal\n");
        return 1;
    }
    if (!strncmp(line, "noend", 5)) {
        Frank_No_End = strstr(line, "off") == NULL;
        printf("OK noend %d\n", Frank_No_End);
        return 1;
    }
    if (!strncmp(line, "shake", 5)) {
        if (strstr(line, "on")) Frank_Screen_Shake = true;
        if (strstr(line, "off")) Frank_Screen_Shake = false;
        printf("OK shake %d\n", Frank_Screen_Shake);
        return 1;
    }
    if (!strcmp(line, "units")) {
        int mine = 0, others = 0;
        for (int i = 0; i < Units.Count(); i++) (Units.Ptr(i)->House == PlayerPtr ? mine : others)++;
        for (int i = 0; i < Infantry.Count(); i++) (Infantry.Ptr(i)->House == PlayerPtr ? mine : others)++;
        printf("UNITS mine %d others %d\n", mine, others);
        return 1;
    }
    return 0;
}
