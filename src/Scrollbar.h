#ifndef _SCROLLBAR_H_
#define _SCROLLBAR_H_

#include "Canvas.h"

/* A scroll bar as on Windows 11: a thin rounded line at rest, which widens into
 * a track with a thicker thumb and small arrows while the pointer is on it. */
struct Scrollbar
{
    enum Part { NONE, UP, PAGE_UP, THUMB, PAGE_DOWN, DOWN };
    static const int WIDTH = 12, ARROW = 14;

    int x, y, h;          /* the strip it occupies, WIDTH wide */
    int total, page, pos; /* of what is scrolled, in any unit; total > page */

    void thumb(int &top, int &height) const;
    Part part(int px, int py) const;
    /* the position that puts the top of the thumb there */
    int posAt(int thumbTop) const;
    /* open: widened; over: the part under the pointer; held: the button is down on it */
    void draw(Canvas &c, bool open, Part over, bool held) const;
};

#endif
