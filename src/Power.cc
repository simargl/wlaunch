/* wlaunch --power: Cancel, Logout, Reboot, Poweroff and Suspend on a dimmed screen */
#include <algorithm>
#include <fcntl.h>
#include <iostream>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "Apps.h"
#include "Fonts.h"
#include "Power.h"
#include "XUtil.h"

struct Seg
{
    double ax, ay, bx, by;
};

static void line(std::vector<Seg> &s, double ax, double ay, double bx, double by)
{
    Seg g = { ax, ay, bx, by };
    s.push_back(g);
}

/* an arc as short lines; angles in degrees, y pointing down, increasing = clockwise */
static void arc(std::vector<Seg> &s, double cx, double cy, double r, double from, double sweep)
{
    const int steps = 48;
    double px = cx + r * cos(from * M_PI / 180), py = cy + r * sin(from * M_PI / 180);
    for (int i = 1; i <= steps; i++)
    {
        double a = (from + sweep * i / steps) * M_PI / 180;
        double x = cx + r * cos(a), y = cy + r * sin(a);
        line(s, px, py, x, y);
        px = x;
        py = y;
    }
}

static double segDistance(double x, double y, const Seg &g)
{
    double dx = g.bx - g.ax, dy = g.by - g.ay;
    double len = dx * dx + dy * dy;
    double t = len > 0 ? ((x - g.ax) * dx + (y - g.ay) * dy) / len : 0;
    t = std::max(0.0, std::min(1.0, t));
    double ex = g.ax + t * dx - x, ey = g.ay + t * dy - y;
    return sqrt(ex * ex + ey * ey);
}

/* the strokes of a symbol in a box 64 wide, centered on 0,0 */
static void shape(Glyph g, std::vector<Seg> &s)
{
    switch (g)
    {
    case CANCEL:
        line(s, -15, -15, 15, 15);
        line(s, 15, -15, -15, 15);
        break;
    case LOGOUT:
        line(s, -2, -24, -22, -24);
        line(s, -22, -24, -22, 24);
        line(s, -22, 24, -2, 24);
        line(s, -8, 0, 24, 0);
        line(s, 24, 0, 13, -11);
        line(s, 24, 0, 13, 11);
        break;
    case REBOOT:
    {
        arc(s, 0, 0, 22, -60, 295);
        /* the head at the end of the arc, pointing along it */
        double a = (-60 + 295) * M_PI / 180;
        double ex = 22 * cos(a), ey = 22 * sin(a), tx = -sin(a), ty = cos(a);
        for (int side = -1; side <= 1; side += 2)
        {
            double r = side * 40 * M_PI / 180;
            double bx = -tx * cos(r) + ty * sin(r), by = -tx * sin(r) - ty * cos(r);
            line(s, ex, ey, ex + 12 * bx, ey + 12 * by);
        }
        break;
    }
    case POWEROFF:
        arc(s, 0, 3, 21, -55, 270);
        line(s, 0, -26, 0, -4);
        break;
    case SUSPEND:
        break; /* a crescent: not made of strokes */
    }
}

/* a symbol with soft edges, drawn by distance to its outline */
void drawGlyph(Canvas &c, Glyph g, int cx, int cy, int size, unsigned int color)
{
    double scale = size / 64.0;
    std::vector<Seg> segs;
    shape(g, segs);
    int half = size / 2 + 3;

    for (int y = cy - half; y <= cy + half; y++)
        for (int x = cx - half; x <= cx + half; x++)
        {
            double px = (x + 0.5 - cx) / scale, py = (y + 0.5 - cy) / scale;
            double d;
            if (g == SUSPEND)
            {
                double outer = sqrt(px * px + py * py) - 22;
                double qx = px - 10, qy = py + 8;
                double inner = sqrt(qx * qx + qy * qy) - 19;
                d = std::max(outer, -inner);
            }
            else
            {
                d = 1e9;
                for (size_t i = 0; i < segs.size(); i++)
                    d = std::min(d, segDistance(px, py, segs[i]));
                d -= 2.8; /* half the stroke */
            }
            double cover = 0.5 - d * scale;
            if (cover <= 0) continue;
            c.blend(x, y, color, (int)(std::min(1.0, cover) * 255));
        }
}

struct Choice
{
    const char *label;
    Glyph glyph;
    unsigned int accent;
    const std::string *command; /* NULL: just close */
};

Bitmap glyphBitmap(Glyph g, int size, unsigned int color)
{
    Canvas c;
    c.reset(size, size);
    drawGlyph(c, g, size / 2, size / 2, size, color);
    Bitmap b;
    b.w = b.h = size;
    b.px.resize((size_t)size * size);
    for (size_t i = 0; i < b.px.size(); i++) /* one color: the alpha is all there is */
        b.px[i] = (c.px[i] >> 24) << 24 | (color & 0xffffffU);
    return b;
}

int runPower(const Options &options, int choice)
{
    Options opt = options;
    Painter painter;
    painter.open();
    Display *dpy = painter.display;
    painter.checkCompositor();

    TextFont font, small;
    loadFonts(opt.font, font, small);
    if (!font.loaded())
    {
        std::cout << "No font found; set font in " << opt.settingsFile() << std::endl;
        return 1;
    }
    int tw = 0, fontH = 0, smallH = 0;
    font.size("Ag", tw, fontH);
    small.size("Ag", tw, smallH);

    if (!opt.iconSize) opt.iconSize = 64;
    if (!opt.backgroundSet) opt.background = 0xf8101014U; /* dark and almost opaque */

    const Choice choices[5] = {
        { "Cancel", CANCEL, 0xffb0b8c4U, NULL },
        { "Logout", LOGOUT, 0xff62a0ffU, &opt.cmdLogout },
        { "Reboot", REBOOT, 0xffffb84dU, &opt.cmdReboot },
        { "Poweroff", POWEROFF, 0xffff6b6bU, &opt.cmdPoweroff },
        { "Suspend", SUSPEND, 0xffb48cffU, &opt.cmdSuspend } };

    int screenW = DisplayWidth(dpy, painter.screen), screenH = DisplayHeight(dpy, painter.screen);
    int tileW = std::max(150, opt.iconSize + 80), tileH = opt.iconSize + 36 + fontH + 28;
    int gap = 24;
    while (5 * tileW + 4 * gap > screenW - 40 && gap > 6) gap -= 2;
    if (5 * tileW + 4 * gap > screenW - 40) tileW = (screenW - 40 - 4 * gap) / 5;
    int rowX = (screenW - (5 * tileW + 4 * gap)) / 2, rowY = screenH * 45 / 100 - tileH / 2;

    Window win = painter.createWindow(screenW, screenH, true);
    XSelectInput(dpy, win, ExposureMask | KeyPressMask | ButtonPressMask | PointerMotionMask);
    XMoveResizeWindow(dpy, win, 0, 0, screenW, screenH);
    XMapRaised(dpy, win);

    bool grabbed = false;
    for (int i = 0; i < 40 && !grabbed; i++)
    {
        grabbed = XGrabKeyboard(dpy, win, True, GrabModeAsync, GrabModeAsync, CurrentTime)
                == GrabSuccess;
        if (!grabbed) usleep(25000);
    }
    XGrabPointer(dpy, win, True, ButtonPressMask | PointerMotionMask, GrabModeAsync,
            GrabModeAsync, None, None, CurrentTime);
    XSetInputFocus(dpy, win, RevertToParent, CurrentTime);

    int selected = std::max(0, std::min(4, choice)), lastX = -1, lastY = -1;
    bool done = false;
    std::string pending;

    Canvas c; /* the size of the screen, so it is kept between redraws */
    int drawn = -1; /* the choice on screen, -1: draw anew */
    while (!done)
    {
        if (selected != drawn)
        {
            drawn = selected;
            /* the screen: all five choices, the selected one lit in its color */
            c.reset(screenW, screenH);
            c.rect(0, 0, screenW, screenH, opt.background, 0);
            for (int i = 0; i < 5; i++)
            {
                int x = rowX + i * (tileW + gap), y = rowY;
                bool on = i == selected;
                if (on)
                    for (int g = 7; g >= 1; g--) /* a soft glow around it */
                        c.rect(x - g, y - g, tileW + 2 * g, tileH + 2 * g,
                                (0x0a + (7 - g) * 5) << 24 | (choices[i].accent & 0xffffffU), 20 + g);
                c.rect(x, y, tileW, tileH, on ? 0xff30323aU : 0x16ffffffU, 20); /* solid: hides the glow behind it */
                if (on) /* a thin line of its color along the top */
                    c.rect(x + 20, y, tileW - 40, 3, choices[i].accent, 1);

                drawGlyph(c, choices[i].glyph, x + tileW / 2, y + 18 + opt.iconSize / 2, opt.iconSize,
                        on ? choices[i].accent : 0xffe2e6ecU);
                int lw = 0, lh = 0;
                std::string label = fit(font, choices[i].label, tileW - 16);
                font.size(label, lw, lh);
                font.draw(c, label, x + (tileW - lw) / 2, y + 18 + opt.iconSize + 18,
                        on ? 0xffffffffU : 0xffc8ccd2U);
            }
            const char *hint = "Left and Right choose    Enter confirms    Esc cancels";
            int hw = 0, hh = 0;
            small.size(hint, hw, hh);
            small.draw(c, hint, (screenW - hw) / 2, rowY + tileH + 40, 0x88ffffffU);
            painter.present(win, c, 0, screenH, 0, 0, true);
        }

        XEvent ev;
        do
        {
            XNextEvent(dpy, &ev);
            switch (ev.type)
            {
            case Expose:
                painter.invalidate();
                drawn = -1;
                break;
            case KeyPress:
            {
                KeySym sym = XLookupKeysym(&ev.xkey, 0);
                /* the unshifted symbol is plain Tab even with Shift held */
                if (sym == XK_Tab && (ev.xkey.state & ShiftMask)) sym = XK_ISO_Left_Tab;
                if (sym == XK_Escape) done = true;
                else if (sym == XK_Left || sym == XK_ISO_Left_Tab || sym == XK_Up)
                    selected = (selected + 4) % 5;
                else if (sym == XK_Right || sym == XK_Tab || sym == XK_Down)
                    selected = (selected + 1) % 5;
                else if (sym == XK_Home) selected = 0;
                else if (sym == XK_End) selected = 4;
                else if (sym == XK_Return || sym == XK_KP_Enter || sym == XK_space)
                {
                    if (choices[selected].command) pending = *choices[selected].command;
                    done = true;
                }
                else if (sym == XK_c || sym == XK_C) done = true;
                else
                {
                    /* the first letter of a choice picks it */
                    const char keys[5] = { 'c', 'l', 'r', 'p', 's' };
                    for (int i = 1; i < 5; i++)
                        if (sym == (KeySym)keys[i] || sym == (KeySym)(keys[i] - 32))
                            selected = i;
                }
                break;
            }
            case MotionNotify:
            {
                bool moved = lastX >= 0 && (ev.xmotion.x != lastX || ev.xmotion.y != lastY);
                lastX = ev.xmotion.x;
                lastY = ev.xmotion.y;
                if (!moved) break;
                for (int i = 0; i < 5; i++)
                {
                    int x = rowX + i * (tileW + gap);
                    if (ev.xmotion.x >= x && ev.xmotion.x < x + tileW && ev.xmotion.y >= rowY
                            && ev.xmotion.y < rowY + tileH)
                        selected = i;
                }
                break;
            }
            case ButtonPress:
            {
                if (ev.xbutton.button != 1) break;
                int hit = -1;
                for (int i = 0; i < 5; i++)
                {
                    int x = rowX + i * (tileW + gap);
                    if (ev.xbutton.x >= x && ev.xbutton.x < x + tileW && ev.xbutton.y >= rowY
                            && ev.xbutton.y < rowY + tileH)
                        hit = i;
                }
                if (hit >= 0 && choices[hit].command) pending = *choices[hit].command;
                done = true; /* a click on the empty screen cancels */
                break;
            }
            }
        } while (!done && XPending(dpy));
    }

    XUngrabKeyboard(dpy, CurrentTime);
    XUngrabPointer(dpy, CurrentTime);
    XDestroyWindow(dpy, win);
    XSync(dpy, False);
    if (!pending.empty()) runShell(pending);
    return 0;
}
