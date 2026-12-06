#ifndef _POWER_H_
#define _POWER_H_

#include "Canvas.h"
#include "Options.h"

enum Glyph { CANCEL, LOGOUT, REBOOT, POWEROFF, SUSPEND };

/* a symbol with soft edges, `size` pixels wide, centered on cx,cy */
void drawGlyph(Canvas &c, Glyph g, int cx, int cy, int size, unsigned int color);

/* the full screen choice of Cancel, Logout, Reboot, Poweroff and Suspend */
int runPower(const Options &opt, int choice = 0); /* 0 Cancel, 1 Logout, 2 Reboot, 3 Poweroff, 4 Suspend */

/* a symbol as an icon, `size` pixels square */
Bitmap glyphBitmap(Glyph g, int size, unsigned int color);

#endif
