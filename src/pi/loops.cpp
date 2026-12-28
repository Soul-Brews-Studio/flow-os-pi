// Which of the loops that exist twice suit this processor: ../core/loops.h. A few milliseconds at the start, while nothing else runs.
#include "pi.h"
#include "../core/loops.h"

enum { DOTS = MATH_RACES, ALL };                               // those of speech, then the one of the picture
static struct race races[ALL];
static int ways[ALL];                                          // what runs now

static void take(int n, int way)
{
    ways[n] = way;
    if (n == DOTS) flow_way(way);
    else math_way(n, way);
}

void loops_start(void)
{
    const size_t size = flow_race_size() > math_race_size() ? flow_race_size() : math_race_size();
    char *memory = new char[size + 64], *room = memory + (64 - (uintptr_t)memory % 64);
    char line[LOG_LENGTH];
    flow_race(&races[DOTS], room, clock_us);
    math_race(races, room, clock_us);
    delete[] memory;
    for (int i = 0; i < ALL; i++) ways[i] = races[i].way;
    int n = text(line, sizeof line, "loops, us as always / for a Cortex-A53:");
    for (int i = ALL - 1; i >= 0; i--) {
        const struct race *r = &races[i];
        n += text(line + n, sizeof line - n, "%s %s %u / %u, takes the %s", i < ALL - 1 ? "," : "", r->name, r->us[0], r->us[1], r->way ? "new" : "old");
        if (!r->same) say("loops: the new one for %s gives other results. It stays off, and this should not be", r->name);
    }
    say("%s", line);
}

void loops_take(int way)                                       // 0 or 1: all of them; -1: what was faster
{
    for (int i = 0; i < ALL; i++) take(i, way < 0 ? races[i].way : way && races[i].same);
}

const struct race *loops_race(int n) { return n < ALL ? &races[n] : NULL; }
int loops_way(int n) { return ways[n]; }
