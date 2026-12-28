#include "pace.h"
#include <math.h>

uint64_t turns_time(const struct turns *t, uint64_t n) { return (uint64_t)(t->begin + (double)n * t->length); }
uint64_t turns_number(const struct turns *t, uint64_t us) { return us > t->begin ? (uint64_t)((us - t->begin) / t->length) : 0; }

// No clock runs exactly like that of the monitor: some millionths of difference are a whole turn after some minutes. The counter tells where the
// monitor really is, and we follow slowly. In the lowest and the highest lines it may stand still
bool turns_see(struct turns *t, uint64_t us, unsigned line)
{
    if (!t->each_line || line * t->each_line < t->length * 0.1 || line * t->each_line > t->length * 0.85) return false;
    const double turns = ((double)us - line * t->each_line + t->before - t->begin) / t->length, off = turns - floor(turns + 0.5);
    if (off <= -0.25 || off >= 0.25) return false;
    t->begin += off * t->length / 8;
    return true;
}

void pace_start(struct pace *p, int fps, float turn)
{
    const int least = (int)ceilf(1000 / (float)fps / turn - 0.05f);                // a monitor with 59.94 Hz is fast enough for 60
    p->turns = p->least = least > 1 ? least : 1;
    p->cell = 8, p->late = p->wait = 0, p->pause = 15, p->odd = false;
}

void pace_late(struct pace *p, float ms, float turn)           // if that is short, others are to blame, and no change helps
{
    if (++p->late < 3 || ms * 1.25f < (float)p->turns * turn) return;
    if (p->cell < 8) p->cell *= 2;
    else if ((float)p->turns * turn < 200) p->turns++;
    p->late = 0;
    if (!p->wait && p->pause < 1800) p->pause *= 2;            // else this is still the same trouble
    p->wait = p->pause;
}

void pace_second(struct pace *p, float ms, float turn, float reserve)
{
    if ((p->odd = !p->odd) && p->late) p->late--;
    if (p->wait) p->wait--;
    if (p->wait || p->late || !ms) return;
    if (p->turns > p->least && ms * reserve < (float)(p->turns - 1) * turn) p->turns--;
    else if (p->cell > 4 && ms * reserve < (float)p->turns * turn) p->cell /= 2;
}
