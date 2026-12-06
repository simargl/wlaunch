#include <algorithm>
#include <math.h>
#include "Scrollbar.h"

/* the colors of the dark theme */
#define TRACK 0xf02c2c2cU
#define THUMB_COLOR 0x8bffffffU
#define ARROW_LIT 0xd0ffffffU

void Scrollbar::thumb(int &top, int &height) const
{
    int room = std::max(0, h - 2 * ARROW); /* between the arrows */
    int most = std::max(1, total - page);
    height = std::max(std::min(30, room), (int)((long long)room * page / std::max(1, total)));
    top = y + ARROW + (int)((long long)(room - height) * std::max(0, std::min(pos, most)) / most);
}

int Scrollbar::posAt(int thumbTop) const
{
    int top, height;
    thumb(top, height);
    int span = h - 2 * ARROW - height, most = std::max(0, total - page);
    if (span <= 0) return 0;
    int at = std::max(0, std::min(span, thumbTop - y - ARROW));
    return (int)(((long long)at * most + span / 2) / span);
}

Scrollbar::Part Scrollbar::part(int px, int py) const
{
    /* a little beyond the strip, so that the very edge of the window counts */
    if (px < x || px >= x + WIDTH + 3 || py < y || py >= y + h) return NONE;
    if (py < y + ARROW) return UP;
    if (py >= y + h - ARROW) return DOWN;
    int top, height;
    thumb(top, height);
    return py < top ? PAGE_UP : py >= top + height ? PAGE_DOWN : THUMB;
}

/* an upright bar with round ends and soft edges */
static void pill(Canvas &c, int x, int y, int w, int h, unsigned int color)
{
    double r = w / 2.0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
        {
            double dx = i + 0.5 - r;
            double dy = std::max(std::max(r - (j + 0.5), (j + 0.5) - (h - r)), 0.0);
            double cover = r + 0.5 - sqrt(dx * dx + dy * dy);
            if (cover > 0) c.blend(x + i, y + j, color, (int)(std::min(1.0, cover) * 255));
        }
}

/* a small filled triangle, 8 wide and 5 high, pointing up or down */
static void arrow(Canvas &c, int cx, int cy, bool up, unsigned int color)
{
    for (int j = 0; j < 5; j++)
    {
        double half = (up ? j + 0.5 : 4.5 - j) * 0.8; /* of this row */
        for (int i = -5; i < 5; i++)
        {
            double cover = std::min(i + 1.0, half) - std::max((double)i, -half);
            if (cover > 0) c.blend(cx + i, cy - 2 + j, color, (int)(std::min(1.0, cover) * 255));
        }
    }
}

void Scrollbar::draw(Canvas &c, bool open, Part over, bool held) const
{
    int top, height, middle = x + WIDTH / 2;
    thumb(top, height);
    if (!open)
    {
        pill(c, middle - 1, top, 2, height, THUMB_COLOR);
        return;
    }
    c.rect(x, y, WIDTH, h, TRACK, WIDTH / 2);
    pill(c, middle - 3, top, 6, height, held && over == THUMB ? 0xa8ffffffU : THUMB_COLOR);
    /* a pressed arrow shrinks a little, as there */
    arrow(c, middle, y + ARROW / 2 + (held && over == UP ? 1 : 0), true, over == UP ? ARROW_LIT : THUMB_COLOR);
    arrow(c, middle, y + h - ARROW / 2 - (held && over == DOWN ? 1 : 0), false,
            over == DOWN ? ARROW_LIT : THUMB_COLOR);
}
