/* wlaunch: type a few letters, press Enter */
#include <algorithm>
#include <dirent.h>
#include <iostream>
#include <locale.h>
#include <math.h>
#include <pwd.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "Apps.h"
#include "Canvas.h"
#include "Fonts.h"
#include "Icons.h"
#include "Calc.h"
#include "Files.h"
#include "Match.h"
#include "Options.h"
#include "Power.h"
#include "Scrollbar.h"
#include "XUtil.h"

#ifndef VERSION
#define VERSION "dev"
#endif

#define MARGIN 12        /* the list style */
#define INPUT_H 36
#define LIST_Y 60

#define PAD 5            /* the grid style: around and between the parts */
#define BAR_H 36         /* the search entry and the logout button */
#define TIP_DELAY 500
#define BAR_LINGER 600   /* the scroll bar stays wide this long after the pointer left */
#define REPEAT_DELAY 400 /* a held arrow or track: first again, then every so often */
#define REPEAT_EVERY 50

#define S_PADX 28        /* the Start style */
#define S_SEARCH_Y 22
#define S_SEARCH_H 40
#define S_HEAD_Y 82      /* "Pinned", "Recommended" and the button at the right */
#define S_HEAD_H 28
#define S_GRID_Y 124
#define S_COLS 6
#define S_CELL_H 88
#define S_REC_H 52
#define S_BAR_H 64
#define S_ROW_H 44       /* in the lists */
#define S_HEAD_ROW 34
#define S_BIG_ROW 76
#define MAX_PINS (S_COLS * 3)
#define MENU_W 196       /* the menu of a right click */
#define MENU_ITEM 34
#define DRAG_START 6     /* pixels before a press on a pinned app becomes a drag */
enum RowType { ROW_HEAD, ROW_APP, ROW_BIG, ROW_FILE };

static std::string configDir()
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg == '/') return std::string(xdg) + "/wlaunch";
    const char *home = getenv("HOME");
    return std::string(home ? home : "") + "/.config/wlaunch";
}

/* a label of up to two lines, broken at a space where the first line fits */
static std::vector<std::string> wrap(TextFont &font, const std::string &label, int maxW)
{
    std::vector<std::string> lines;
    int tw = 0, th = 0;
    font.size(label, tw, th);
    if (tw <= maxW)
    {
        lines.push_back(label);
        return lines;
    }
    for (size_t sp = label.rfind(' '); sp != std::string::npos && sp > 0;
            sp = sp ? label.rfind(' ', sp - 1) : std::string::npos)
    {
        font.size(label.substr(0, sp), tw, th);
        if (tw > maxW) continue;
        lines.push_back(label.substr(0, sp));
        lines.push_back(fit(font, label.substr(sp + 1), maxW));
        return lines;
    }
    lines.push_back(fit(font, label, maxW));
    return lines;
}

/* whether the app does nothing but start this program: its Exec line is the
 * program, with or without a path, and at most codes for files and URLs */
static bool startsOnly(const App &app, const std::string &program)
{
    std::string only;
    for (size_t from = 0; from < app.exec.size(); )
    {
        size_t to = app.exec.find(' ', from);
        if (to == std::string::npos) to = app.exec.size();
        std::string word = app.exec.substr(from, to - from);
        from = to + 1;
        if (word.empty() || word[0] == '%' || word.compare(0, 2, "\"%") == 0) continue;
        if (!only.empty()) return false;
        only = word;
    }
    return only.substr(only.rfind('/') + 1) == program;
}

static size_t before(const std::string &s, size_t at)
{
    if (at == 0) return 0;
    do { at--; } while (at > 0 && (s[at] & 0xc0) == 0x80);
    return at;
}

static size_t after(const std::string &s, size_t at)
{
    if (at >= s.size()) return s.size();
    do { at++; } while (at < s.size() && (s[at] & 0xc0) == 0x80);
    return at;
}

static std::string trimmed(const std::string &s);

/* a file or folder, as something that can be chosen like an application */
static App fileApp(const FileHit &h)
{
    App a;
    a.id = "file:" + h.path;
    a.file = h.path;
    a.name = h.name;
    a.nameLow = lowerCase(h.name);
    a.comment = h.dir;
    a.icon = fileIconName(h);
    return a;
}

class Launcher
{
public:
    Launcher(const Options &o) : opt(o), dpy(NULL), win(None), xim(NULL), xic(NULL), fontH(0),
            smallH(0), caret(0), selected(0), first(0), winX(0), winY(0), winW(0), winH(0), rowH(0),
            done(false), lastX(-1), lastY(-1), power(false), cols(1), rowsShown(1), cellW(0),
            cellH(0), gridX(PAD), gridY(PAD), gridW(0), gridH(0), barY(0), entryW(0), btnX(0),
            hovered(-1), overButton(false), tipAt(0), tipShown(false), tipX(0), tipY(0),
            cmdsLoaded(false), completionIndex(-1), runTyped(false), pinnedCount(0), rowFirst(0), recRows(0), barTop(0),
            listTop(0), listH(0), recY(0), allApps(false), overPower(false), overAll(false), barOpen(false),
            barOver(Scrollbar::NONE), barHeld(Scrollbar::NONE), grabbedAt(0), closeAt(0), repeatAt(0),
            calcOn(false), powerChoice(0), menuOpen(false), menuApp(-1), menuHot(-1), menuX(0), menuY(0),
            menuPinned(false), menuFull(false), dragFrom(-1), dragMoved(false), dropAt(-1), dragX(0),
            dragY(0) {}
    ~Launcher();

    int run();
    bool wantsPower() const { return power; }
    int powerPick() const { return powerChoice; } /* what to choose on the power screen */

private:
    Options opt;
    Painter painter;
    Display *dpy;
    Window win;
    XIM xim;
    XIC xic;
    TextFont font, smallFont;
    Canvas canvas;       /* reused, so a redraw allocates nothing for it */
    int fontH, smallH;

    std::vector<App> apps;
    std::map<std::string, int> history;
    std::string query;
    size_t caret;
    std::vector<int> results;
    int selected, first; /* list: first result shown; grid: first row shown */
    std::map<std::string, Bitmap> icons; /* by icon name */
    int winX, winY, winW, winH, rowH;
    bool done;
    int lastX, lastY;
    bool power;          /* the logout button was used */
    Atom quitAtom, runningAtom;

    /* the grid */
    int cols, rowsShown, cellW, cellH, gridX, gridY, gridW, gridH, barY, entryW, btnX;
    int hovered;
    bool overButton;
    long long tipAt;     /* when the tooltip comes, 0: none waiting */
    bool tipShown;
    std::string tipText;
    int tipX, tipY;

    /* completing the first word as a command, with Tab */
    std::vector<std::pair<std::string, std::string> > commands; /* on the PATH: name, file */
    std::vector<std::string> completions;
    bool cmdsLoaded;
    std::string completionBase, completionText;
    int completionIndex;
    bool runTyped;       /* Enter runs the completed command: no result is chosen */
    int marked() const { return runTyped ? -1 : selected; }

    bool toggleRunning();
    void setupFonts();
    void refresh();
    void layout();
    int visible() const { return std::min<int>(opt.rows, results.size()); }
    void draw();
    void drawList();
    void drawGrid();
    const Bitmap &iconOf(int index);
    void key(XKeyEvent &ev);
    void button(XButtonEvent &ev);
    void motion(XMotionEvent &ev);
    void move(int by);
    void launch(int row);
    void erase(size_t from, size_t to);
    void eraseWord();

    /* the Start style */
    struct Row { int type, entry, h; std::string text; };
    std::vector<int> entries;     /* what can be chosen: indexes into apps */
    std::vector<Row> rows;        /* the list views: headings and entries */
    int pinnedCount, rowFirst, recRows, barTop, listTop, listH, recY;
    bool allApps, overPower, overAll;
    std::string user;
    void buildStart();
    void drawStart();
    int startAt(int x, int y) const;
    bool onAllButton(int x, int y) const;
    bool onPowerButton(int x, int y) const;
    bool homeView() const { return query.empty() && !allApps; }
    void startGoTo(int index);
    bool startNavigate(KeySym sym);
    void startScroll(int by);
    void startEnsureVisible();
    int entryRow(int entry) const;
    int maxFirst() const;
    int listTotal() const;
    void launchApp(int app);

    int totalRows() const { return ((int)results.size() + cols - 1) / cols; }
    int cellAt(int x, int y) const;
    bool onButton(int x, int y) const { return x >= btnX && x < btnX + BAR_H && y >= barY && y < barY + BAR_H; }
    bool onClear(int x, int y) const;
    void goTo(int index);
    void scroll(int rows);
    bool navigate(KeySym sym);
    void hideTip() { tipAt = 0; tipShown = false; }

    /* the scroll bar, in every style */
    bool barOpen;                      /* widened */
    Scrollbar::Part barOver, barHeld;  /* under the pointer; with the button down on it */
    int grabbedAt;                     /* where on the thumb it was taken */
    long long closeAt, repeatAt;       /* 0: nothing waiting */

    /* what is found besides applications: files, power words; and a sum */
    std::vector<App> extra;      /* indexes from apps.size() on lead here */
    bool calcOn;
    std::string calcText;
    int powerChoice;
    const App &appAt(int index) const { return index < (int)apps.size() ? apps[index] : extra[index - apps.size()]; }
    void addExtras();
    void drawCalcCard(Canvas &c);

    /* the pinned applications, the menu of a right click, and moving pins by dragging */
    bool menuOpen;
    int menuApp, menuHot, menuX, menuY;
    bool menuPinned, menuFull;
    int dragFrom;                /* the pinned entry pressed on */
    bool dragMoved;
    int dropAt, dragX, dragY;
    std::vector<int> computePins() const;
    void savePins(const std::vector<int> &pins);
    void pinApp(int app);
    void unpinApp(int app);
    void movePin(int from, int to);
    void openMenu(int app, int x, int y);
    void drawMenu(Canvas &c);
    int menuItemAt(int x, int y) const;
    bool menuButton(XButtonEvent &ev);
    void menuMotion(XMotionEvent &ev);
    int pinCellAt(int x, int y) const;
    bool dragRelease(XButtonEvent &ev);

    bool scrollbar(Scrollbar &bar) const;
    void drawBar(Canvas &c);
    void resetBar();
    void setScroll(int pos, int direction);
    void scrollList(int by);
    void barStep(Scrollbar::Part part);
    bool barPress(XButtonEvent &ev);
    bool barMotion(XMotionEvent &ev);
    void barRelease(XButtonEvent &ev);
    void timers();
    void complete(int direction);
    void enter();
};

Launcher::~Launcher()
{
    if (xic) XDestroyIC(xic);
    if (xim) XCloseIM(xim);
}

/* a second start closes the first one, so one key both opens and closes it */
bool Launcher::toggleRunning()
{
    std::vector<long> other = property(dpy, painter.root, "_WLAUNCH_WINDOW", 1);
    if (other.empty() || !other[0]) return false;

    XWindowAttributes attr;
    if (!XGetWindowAttributes(dpy, (Window)other[0], &attr))
        return false; /* left behind by a crash */
    sendMessage(dpy, (Window)other[0], NoEventMask, (Window)other[0], quitAtom);
    XSync(dpy, False);
    return true;
}

void Launcher::setupFonts()
{
    loadFonts(opt.font, font, smallFont);
    int w = 0;
    font.size("Ag", w, fontH);
    smallFont.size("Ag", w, smallH);
}

/* a new list of results: the first one is chosen */
void Launcher::refresh()
{
    results = search(apps, query, history);
    addExtras();
    selected = first = 0;
    runTyped = false;
    hovered = -1;
    hideTip();
    resetBar();
    layout();
    if (opt.start) buildStart();
}

void Launcher::layout()
{
    int screenW = DisplayWidth(dpy, painter.screen), screenH = DisplayHeight(dpy, painter.screen);

    if (opt.start)
    {
        /* above the panel, in the middle: search, pinned apps, recommended, user and power */
        winW = std::min(opt.width ? opt.width : 700, screenW - 20);
        winH = std::max(320, std::min(opt.height ? opt.height : 720, screenH - 20));
        barTop = winH - S_BAR_H;
        listTop = S_GRID_Y;
        listH = barTop - 8 - listTop;
        recY = S_GRID_Y + 3 * S_CELL_H + 14;
        recRows = std::max(0, std::min(3, (barTop - (recY + S_HEAD_H + 12)) / S_REC_H));

        /* the bottom edge of the work area is where the panel begins */
        int bottom = screenH - 48;
        std::vector<long> area = property(dpy, painter.root, "_NET_WORKAREA", 4);
        if (area.size() >= 4 && area[1] + area[3] > screenH / 2)
            bottom = area[1] + area[3];
        winX = (screenW - winW) / 2;
        winY = std::max(0, bottom - opt.margin - winH);
        XMoveResizeWindow(dpy, win, winX, winY, winW, winH);
        return;
    }

    if (opt.grid)
    {
        /* as dlauncher: a grid above, the search entry and the logout button below */
        winW = std::min(opt.width ? opt.width : 750, screenW - 20);
        winH = std::min(opt.height ? opt.height : 600, screenH - 20);
        gridX = gridY = PAD;
        gridW = winW - 2 * PAD;
        gridH = winH - 3 * PAD - BAR_H;
        barY = winH - PAD - BAR_H;
        btnX = winW - PAD - BAR_H;
        entryW = btnX - PAD - PAD;

        cols = std::max(1, opt.columns);
        cellW = gridW / cols;
        /* whole rows only: the height is shared out between as many as fit */
        int natural = opt.iconSize + 14 + 2 * fontH + 8 + 10;
        rowsShown = std::max(1, (gridH + natural / 2) / natural);
        cellH = gridH / rowsShown;
        if (totalRows() > rowsShown) /* leave room for the scroll bar */
        {
            gridW = winW - 2 * PAD - 9;
            cellW = gridW / cols;
        }
        if (first > std::max(0, totalRows() - rowsShown)) first = std::max(0, totalRows() - rowsShown);

        winX = (screenW - winW) / 2;
        winY = (screenH - winH) / 2;
        XMoveResizeWindow(dpy, win, winX, winY, winW, winH);
        return;
    }

    int rows = visible();
    winH = LIST_Y + (rows ? rows * rowH : 36) + MARGIN - (rows ? 0 : 4);
    winW = std::min(opt.width ? opt.width : 600, screenW - 20);
    winX = (screenW - winW) / 2;
    winY = std::max(0, std::min(screenH * opt.top / 100, screenH - winH - 10));
    XMoveResizeWindow(dpy, win, winX, winY, winW, winH);
}

const Bitmap &Launcher::iconOf(int index)
{
    const App &app = appAt(index);
    std::string key = app.icon.empty() ? app.id : app.icon;
    std::map<std::string, Bitmap>::iterator found = icons.find(key);
    if (found != icons.end()) return found->second;

    if (app.id.compare(0, 6, "power:") == 0) /* drawn, as on the power screen */
    {
        int choice = app.id[6] - '0';
        return icons[key] = glyphBitmap(choice ? (Glyph)choice : POWEROFF, opt.iconSize, 0xffe2e6ecU);
    }
    return icons[key] = appIcon(app.icon, opt.iconSize);
}

void Launcher::draw()
{
    if (opt.start) drawStart();
    else if (opt.grid) drawGrid();
    else drawList();
}

void Launcher::drawList()
{
    Canvas &c = canvas;
    c.reset(winW, winH);
    c.rect(0, 0, winW, winH, opt.background, painter.composited ? 10 : 0);

    /* the search box */
    c.rect(MARGIN, MARGIN, winW - 2 * MARGIN, INPUT_H, 0x1effffffU, 8);
    int ty = MARGIN + (INPUT_H - fontH) / 2, tx = MARGIN + 12;
    if (query.empty())
        font.draw(c, "Type to search", tx, ty, 0x80ffffffU);
    else
        font.draw(c, fit(font, query, winW - 2 * MARGIN - 24), tx, ty, 0xffffffffU);
    int cw = 0, ch = 0;
    if (caret) font.size(query.substr(0, caret), cw, ch);
    c.rect(std::min(tx + cw, winW - MARGIN - 6), ty, 1, fontH, 0xffffffffU, 0);

    int rows = visible();
    if (!rows)
    {
        if (calcOn)
        {
            int rw = 0, rh = 0;
            font.size("= " + calcText, rw, rh);
            font.draw(c, "= " + calcText, tx, LIST_Y + 4, 0xffffffffU);
            smallFont.draw(c, "Enter copies the result", tx + rw + 16, LIST_Y + 4 + (fontH - smallH) / 2,
                    0x99ffffffU);
        }
        else
            smallFont.draw(c, "No matching applications", tx, LIST_Y + 6, 0x99ffffffU);
    }

    int textX = MARGIN + 12 + opt.iconSize + 12;
    int textW = winW - MARGIN - 14 - textX - 8;
    for (int i = 0; i < rows; i++)
    {
        int index = first + i;
        const App &app = appAt(results[index]);
        int y = LIST_Y + i * rowH;

        if (index == marked())
        {
            c.rect(MARGIN, y, winW - 2 * MARGIN, rowH - 2, 0x2effffffU, 8);
            c.rect(MARGIN + 3, y + (rowH - 2 - 16) / 2, 3, 16, 0xff60cdffU, 2);
        }

        const Bitmap &icon = iconOf(results[index]);
        int iy = y + (rowH - 2 - opt.iconSize) / 2;
        if (icon.empty())
            c.rect(MARGIN + 12, iy, opt.iconSize, opt.iconSize, 0x30ffffffU, 6);
        else
            c.image(icon, MARGIN + 12 + (opt.iconSize - icon.w) / 2, iy + (opt.iconSize - icon.h) / 2,
                    icon.w, icon.h, 255);

        const std::string &about = app.comment.empty() ? app.generic : app.comment;
        int block = fontH + (about.empty() ? 0 : 2 + smallH);
        int ny = y + (rowH - 2 - block) / 2;
        font.draw(c, fit(font, app.name, textW), textX, ny, 0xffffffffU);
        if (!about.empty())
            smallFont.draw(c, fit(smallFont, about, textW), textX, ny + fontH + 2, 0xffa8a8a8U);
    }

    drawBar(c);

    painter.present(win, c, 0, winH, winX, winY, true);
}

bool Launcher::onClear(int x, int y) const
{
    return !query.empty() && x >= PAD + entryW - 30 && x < PAD + entryW && y >= barY && y < barY + BAR_H;
}

void Launcher::drawGrid()
{
    Canvas &c = canvas;
    c.reset(winW, winH);
    c.rect(0, 0, winW, winH, opt.background, painter.composited ? 10 : 0);

    int n = results.size();
    if (!n && calcOn)
    {
        std::string text = "= " + calcText, hint = "Press Enter to copy the result";
        int tw = 0, th = 0, hw = 0, hh = 0;
        font.size(text, tw, th);
        smallFont.size(hint, hw, hh);
        font.draw(c, text, (winW - tw) / 2, gridY + gridH / 2 - th, 0xffffffffU);
        smallFont.draw(c, hint, (winW - hw) / 2, gridY + gridH / 2 + 8, 0x99ffffffU);
    }
    else if (!n)
    {
        std::string text = query.empty() ? "No applications found" : "Nothing found. Enter runs it as a command.";
        int tw = 0, th = 0;
        font.size(text, tw, th);
        font.draw(c, text, (winW - tw) / 2, gridY + gridH / 2 - th, 0x99ffffffU);
    }

    for (int r = 0; r < rowsShown; r++)
        for (int col = 0; col < cols; col++)
        {
            int k = (first + r) * cols + col;
            if (k >= n) break;
            const App &app = appAt(results[k]);
            int x = gridX + col * cellW, y = gridY + r * cellH;

            if (k == marked())
                c.rect(x + 3, y + 2, cellW - 6, cellH - 6, 0x30ffffffU, 8);
            else if (k == hovered)
                c.rect(x + 3, y + 2, cellW - 6, cellH - 6, 0x16ffffffU, 8);

            const Bitmap &icon = iconOf(results[k]);
            int ix = x + (cellW - opt.iconSize) / 2, iy = y + 8;
            if (icon.empty())
                c.rect(ix, iy, opt.iconSize, opt.iconSize, 0x30ffffffU, opt.iconSize / 5);
            else
                c.image(icon, ix + (opt.iconSize - icon.w) / 2, iy + (opt.iconSize - icon.h) / 2,
                        icon.w, icon.h, 255);

            std::vector<std::string> lines = wrap(font, app.name, cellW - 16);
            for (size_t l = 0; l < lines.size(); l++)
            {
                int lw = 0, lh = 0;
                font.size(lines[l], lw, lh);
                font.draw(c, lines[l], x + (cellW - lw) / 2, iy + opt.iconSize + 6 + (int)l * fontH,
                        0xffffffffU);
            }
        }

    drawBar(c);

    /* the search entry, with a magnifier and, once there is text, a clear mark */
    c.rect(PAD, barY, entryW, BAR_H, 0x26ffffffU, 8);
    int mx = PAD + 17, my = barY + BAR_H / 2 - 2;
    for (int deg = 0; deg < 360; deg += 4)
        c.rect(mx + (int)floor(5.5 * cos(deg * 3.14159265 / 180) + 0.5),
               my + (int)floor(5.5 * sin(deg * 3.14159265 / 180) + 0.5), 2, 2, 0xb0ffffffU, 0);
    for (int k = 0; k < 5; k++)
        c.rect(mx + 4 + k, my + 4 + k, 2, 2, 0xb0ffffffU, 0);

    int tx = PAD + 34, ty = barY + (BAR_H - fontH) / 2;
    if (query.empty())
        font.draw(c, "Search applications...", tx, ty, 0x80ffffffU);
    else
        font.draw(c, fit(font, query, entryW - 34 - 36), tx, ty, 0xffffffffU);
    int cw = 0, ch = 0;
    if (!query.empty()) font.size(fit(font, query, entryW - 34 - 36), cw, ch);
    c.rect(std::min(tx + cw, PAD + entryW - 36), ty, 1, fontH, 0xffffffffU, 0);
    if (!query.empty())
        drawGlyph(c, CANCEL, PAD + entryW - 16, barY + BAR_H / 2, 12, 0xb0ffffffU);

    /* the logout button */
    c.rect(btnX, barY, BAR_H, BAR_H, overButton ? 0x30ffffffU : 0x16ffffffU, 8);
    static Bitmap logoutIcon;
    static bool logoutTried = false;
    if (!logoutTried)
    {
        logoutTried = true;
        logoutIcon = appIcon("gnome-session-logout", 20);
    }
    if (!logoutIcon.empty())
        c.image(logoutIcon, btnX + (BAR_H - logoutIcon.w) / 2, barY + (BAR_H - logoutIcon.h) / 2,
                logoutIcon.w, logoutIcon.h, 255);
    else
        drawGlyph(c, LOGOUT, btnX + BAR_H / 2, barY + BAR_H / 2, 20, 0xffe2e6ecU);

    /* what the pointer rests on: the comment of an application, "Logout" */
    if (tipShown && !tipText.empty())
    {
        std::string text = fit(font, tipText, 400);
        int tw = 0, th = 0;
        font.size(text, tw, th);
        int bw = tw + 20, bh = th + 12;
        int bx = std::max(2, std::min(tipX, winW - bw - 2)), by = std::max(2, std::min(tipY, winH - bh - 2));
        c.rect(bx, by, bw, bh, 0xf4101014U, 6);
        c.rect(bx, by, bw, 1, 0x30ffffffU, 0);
        font.draw(c, text, bx + 10, by + 6, 0xfff0f0f0U);
    }

    painter.present(win, c, 0, winH, winX, winY, true);
}

/* the result under a point of the grid, or -1 */
int Launcher::cellAt(int x, int y) const
{
    if (x < gridX || y < gridY || x >= gridX + gridW || y >= gridY + rowsShown * cellH) return -1;
    int col = std::min(cols - 1, (x - gridX) / cellW), row = (y - gridY) / cellH;
    int k = (first + row) * cols + col;
    return k < (int)results.size() ? k : -1;
}

/* the chosen result, with the grid scrolled to show it */
void Launcher::goTo(int index)
{
    int n = results.size();
    if (!n) return;
    runTyped = false;
    selected = std::max(0, std::min(n - 1, index));
    int row = selected / cols;
    if (row < first) first = row;
    if (row >= first + rowsShown) first = row - rowsShown + 1;
}

/* the wheel: whole rows; the chosen one stays on screen */
void Launcher::scroll(int rows)
{
    runTyped = false;
    first = std::max(0, std::min(std::max(0, totalRows() - rowsShown), first + rows));
    int row = selected / cols;
    if (row < first) selected = first * cols + selected % cols;
    else if (row >= first + rowsShown) selected = (first + rowsShown - 1) * cols + selected % cols;
    selected = std::min(selected, std::max(0, (int)results.size() - 1));
}

bool Launcher::navigate(KeySym sym)
{
    int n = results.size();
    switch (sym)
    {
    case XK_Left: goTo(selected - 1); return true;
    case XK_Right: goTo(selected + 1); return true;
    case XK_Up: goTo(selected - cols); return true;
    case XK_Down:
        /* from a partly filled last row, down goes to the very last one */
        if (selected + cols > n - 1 && selected / cols < (n - 1) / cols) goTo(n - 1);
        else if (selected + cols <= n - 1) goTo(selected + cols);
        return true;
    case XK_Page_Up: goTo(selected - rowsShown * cols); return true;
    case XK_Page_Down: goTo(selected + rowsShown * cols); return true;
    case XK_Home: goTo(0); return true;
    case XK_End: goTo(n - 1); return true;
    }
    return false;
}

/* the selection moves, and the list with it when it must */
void Launcher::move(int by)
{
    int n = results.size();
    if (!n) return;
    runTyped = false;
    selected = std::max(0, std::min(n - 1, selected + by));
    int rows = visible();
    if (selected < first) first = selected;
    if (selected >= first + rows) first = selected - rows + 1;
}

void Launcher::launchApp(int index)
{
    if (index >= (int)apps.size()) /* a file, or the power screen */
    {
        const App &x = appAt(index);
        if (x.id.compare(0, 6, "power:") == 0)
        {
            power = true;
            powerChoice = x.id[6] - '0';
        }
        else
            openFile(x.file);
        done = true;
        return;
    }
    const App &app = apps[index];
    if (::launchApp(app))
    {
        saveLaunch(opt.historyFile(), app.id);
        saveRecent(opt.recentFile(), app.id);
    }
    done = true;
}

void Launcher::launch(int row)
{
    if (opt.start)
    {
        if (row >= 0 && row < (int)entries.size()) launchApp(entries[row]);
        return;
    }
    if (row < 0 || row >= (int)results.size()) return;
    launchApp(results[row]);
}

/* Enter: the chosen application, or else what was typed, as a command */
void Launcher::enter()
{
    if (calcOn)
    {
        copyToClipboard(calcText);
        done = true;
        return;
    }
    if (!runTyped && (opt.start ? !entries.empty() : !results.empty()))
        launch(selected);
    else if (!query.empty())
    {
        runShell(query);
        done = true;
    }
}

void Launcher::erase(size_t from, size_t to)
{
    query.erase(from, to - from);
    caret = from;
}

/* back to the start of the word before the cursor */
void Launcher::eraseWord()
{
    size_t at = caret;
    while (at > 0 && query[at - 1] == ' ') at--;
    while (at > 0 && query[at - 1] != ' ') at--;
    erase(at, caret);
}

/* Tab: the programs on the PATH that start with what was typed, one after another */
void Launcher::complete(int direction)
{
    if (!cmdsLoaded)
    {
        cmdsLoaded = true;
        std::set<std::pair<std::string, std::string> > names; /* name, file */
        const char *path = getenv("PATH");
        std::string all = path && *path ? path : "/usr/local/bin:/usr/bin:/bin";
        for (size_t from = 0; from <= all.size(); )
        {
            size_t to = all.find(':', from);
            if (to == std::string::npos) to = all.size();
            std::string dir = all.substr(from, to - from);
            from = to + 1;
            DIR *d = opendir(dir.c_str());
            if (!d) continue;
            while (struct dirent *e = readdir(d))
            {
                if (e->d_name[0] != '.' && e->d_type != DT_DIR)
                    names.insert(std::make_pair(std::string(e->d_name), dir + "/" + e->d_name));
            }
            closedir(d);
        }
        commands.assign(names.begin(), names.end());
    }

    if (completionBase.empty() || query != completionText)
    {
        completionBase = query;
        completions.clear();
        completionIndex = -1;
        std::string low = lowerCase(query);
        for (size_t i = 0; i < commands.size() && !low.empty(); i++)
        {
            const std::string &name = commands[i].first;
            struct stat st;
            if (lowerCase(name).compare(0, low.size(), low) == 0
                    && (completions.empty() || completions.back() != name)
                    && stat(commands[i].second.c_str(), &st) == 0 && S_ISREG(st.st_mode)
                    && access(commands[i].second.c_str(), X_OK) == 0)
                completions.push_back(name);
        }
    }
    if (completions.empty()) return;

    int n = completions.size();
    completionIndex = (completionIndex + direction + n) % n;
    query = completionText = completions[completionIndex];
    caret = query.size();
    refresh();

    /* an application that just starts this program is chosen, as it knows
     * about a terminal and the like; otherwise Enter runs what was completed */
    runTyped = true;
    for (size_t i = 0; i < results.size(); i++)
        if (results[i] < (int)apps.size() && startsOnly(apps[results[i]], query))
        {
            if (opt.start) startGoTo(i);
            else goTo(i);
            break;
        }
}

void Launcher::key(XKeyEvent &ev)
{
    char buf[128];
    KeySym sym = NoSymbol;
    int n = 0;
    if (xic)
    {
        Status status = 0;
        n = Xutf8LookupString(xic, &ev, buf, sizeof(buf) - 1, &sym, &status);
        if (status == XBufferOverflow || status == XLookupNone) n = 0;
        if (status != XLookupChars && status != XLookupBoth && status != XLookupKeySym)
            return;
        if (status == XLookupKeySym) n = 0;
    }
    else
        n = XLookupString(&ev, buf, sizeof(buf) - 1, &sym, NULL);
    buf[std::max(n, 0)] = 0;

    bool ctrl = ev.state & ControlMask;
    std::string old = query;
    int rows = std::max(1, visible());
    hideTip();

    /* Escape closes a menu, or lets go of a pin that is being dragged, and nothing else */
    if (menuOpen || dragFrom >= 0)
    {
        bool escape = sym == XK_Escape;
        menuOpen = false;
        dragFrom = -1;
        dragMoved = false;
        dropAt = -1;
        if (escape)
        {
            draw();
            return;
        }
    }

    /* after Tab, down goes to the first result */
    if (runTyped && (sym == XK_Down || (ctrl && (sym == XK_n || sym == XK_j))))
    {
        runTyped = false;
        draw();
        return;
    }

    if (opt.start)
    {
        caret = query.size();
        if (sym == XK_Escape && allApps && query.empty())
        {
            allApps = false; /* back to the start view */
            refresh();
            draw();
            return;
        }
        if (ctrl && (sym == XK_n || sym == XK_j)) sym = XK_Down;
        else if (ctrl && (sym == XK_p || sym == XK_k)) sym = XK_Up;
        else if (!ctrl && (sym == XK_Tab || sym == XK_ISO_Left_Tab))
        {
            complete(sym == XK_Tab ? 1 : -1);
            draw();
            return;
        }
        if ((!ctrl || sym == XK_Down || sym == XK_Up) && startNavigate(sym))
        {
            draw();
            return;
        }
    }
    else if (opt.grid)
    {
        caret = query.size(); /* the entry has no cursor to move */
        if (!ctrl && navigate(sym))
        {
            draw();
            return;
        }
        if (sym == XK_Tab || sym == XK_ISO_Left_Tab)
        {
            complete(sym == XK_Tab ? 1 : -1);
            draw();
            return;
        }
    }

    switch (sym)
    {
    case XK_Escape: done = true; return;
    case XK_Return:
    case XK_KP_Enter: enter(); return;
    case XK_Down: move(1); break;
    case XK_Up: move(-1); break;
    case XK_Tab: move(1); break;
    case XK_ISO_Left_Tab: move(-1); break;
    case XK_Page_Down: move(rows); break;
    case XK_Page_Up: move(-rows); break;
    case XK_Left: caret = before(query, caret); break;
    case XK_Right: caret = after(query, caret); break;
    case XK_Home: caret = 0; break;
    case XK_End: caret = query.size(); break;
    case XK_BackSpace:
        if (ctrl)
            eraseWord();
        else
            erase(before(query, caret), caret);
        break;
    case XK_Delete: erase(caret, after(query, caret)); break;
    default:
        if (ctrl)
        {
            if (sym == XK_u) erase(0, caret);
            else if (sym == XK_a) caret = 0;
            else if (sym == XK_e) caret = query.size();
            else if (sym == XK_n || sym == XK_j) { if (opt.grid) goTo(selected + cols); else move(1); }
            else if (sym == XK_p || sym == XK_k) { if (opt.grid) goTo(selected - cols); else move(-1); }
            else if (sym == XK_w) eraseWord();
            else if (sym == XK_c) done = true;
        }
        else if (n > 0 && (unsigned char)buf[0] >= 32 && buf[0] != 127)
        {
            std::string text;
            for (int i = 0; i < n; i++)
                if ((unsigned char)buf[i] >= 32 && buf[i] != 127) text += buf[i];
            query.insert(caret, text);
            caret += text.size();
        }
        else
            return;
    }

    if (query != old)
        refresh();
    draw();
}

void Launcher::button(XButtonEvent &ev)
{
    hideTip();
    if (ev.window != win || ev.x < 0 || ev.y < 0 || ev.x >= winW || ev.y >= winH)
    {
        done = true; /* a click outside closes it */
        return;
    }

    if (menuOpen)
    {
        menuButton(ev);
        return;
    }
    if (ev.button == 1 && barPress(ev)) return;

    if (opt.start)
    {
        if (ev.button == 1)
        {
            int k = startAt(ev.x, ev.y);
            if (k >= 0 && homeView() && k < pinnedCount)
            {
                /* a click starts it when the button is let go; moving first drags it */
                dragFrom = k;
                dragMoved = false;
                dropAt = -1;
                dragX = ev.x;
                dragY = ev.y;
            }
            else if (k >= 0) launch(k);
            else if (onPowerButton(ev.x, ev.y))
            {
                power = true;
                done = true;
            }
            else if (onAllButton(ev.x, ev.y))
            {
                allApps = !allApps;
                hovered = -1;
                refresh();
                draw();
            }
            else if (!query.empty() && ev.x >= winW - S_PADX - 40 && ev.y >= S_SEARCH_Y
                    && ev.y < S_SEARCH_Y + S_SEARCH_H)
            {
                query.clear();
                caret = 0;
                refresh();
                draw();
            }
            else if (calcOn && ev.x >= S_PADX && ev.x < winW - S_PADX && ev.y >= listTop + 10
                    && ev.y < listTop + 102)
                enter();
        }
        else if (ev.button == 3)
        {
            int k = startAt(ev.x, ev.y);
            if (k >= 0 && entries[k] < (int)apps.size()) /* applications only */
            {
                openMenu(entries[k], ev.x, ev.y);
                draw();
            }
        }
        else if (ev.button == 4 || ev.button == 5)
        {
            hovered = -1;
            startScroll(ev.button == 4 ? -3 : 3);
            draw();
        }
        return;
    }

    if (opt.grid)
    {
        if (ev.button == 1)
        {
            int k = cellAt(ev.x, ev.y);
            if (k >= 0) launch(k);
            else if (onButton(ev.x, ev.y))
            {
                power = true; /* the power screen takes over */
                done = true;
            }
            else if (onClear(ev.x, ev.y))
            {
                query.clear();
                caret = 0;
                refresh();
                draw();
            }
        }
        else if (ev.button == 4 || ev.button == 5)
        {
            scroll(ev.button == 4 ? -1 : 1);
            draw();
        }
        return;
    }

    int rows = visible();
    if (ev.button == 1)
    {
        int row = (ev.y - LIST_Y) / rowH;
        if (ev.y >= LIST_Y && row < rows)
            launch(first + row);
    }
    else if (ev.button == 4 || ev.button == 5)
    {
        scrollList(ev.button == 4 ? -1 : 1);
        draw();
    }
}

void Launcher::motion(XMotionEvent &ev)
{
    /* only a real movement chooses: the window may appear under the pointer */
    bool moved = lastX >= 0 && (ev.x != lastX || ev.y != lastY);
    lastX = ev.x;
    lastY = ev.y;
    if ((!moved && barHeld == Scrollbar::NONE) || ev.window != win) return;
    if (barMotion(ev)) return;
    if (menuOpen)
    {
        menuMotion(ev);
        return;
    }
    if (dragFrom >= 0)
    {
        if (!dragMoved && (abs(ev.x - dragX) > DRAG_START || abs(ev.y - dragY) > DRAG_START))
        {
            dragMoved = true;
            hovered = -1;
            hideTip();
        }
        if (dragMoved)
        {
            dragX = ev.x;
            dragY = ev.y;
            dropAt = pinCellAt(ev.x, ev.y);
            draw();
        }
        return;
    }

    if (opt.start)
    {
        int k = startAt(ev.x, ev.y);
        bool pw = onPowerButton(ev.x, ev.y), all = onAllButton(ev.x, ev.y);
        if (k == hovered && pw == overPower && all == overAll) return;

        hovered = k;
        overPower = pw;
        overAll = all;
        if (k >= 0)
        {
            selected = k;
            runTyped = false;
        }
        hideTip();
        if (k >= 0 && !appAt(entries[k]).comment.empty())
        {
            tipText = appAt(entries[k]).comment;
            tipX = ev.x + 10;
            tipY = ev.y + 22;
            tipAt = nowMs() + TIP_DELAY;
        }
        else if (pw)
        {
            tipText = "Power";
            tipX = ev.x - 40;
            tipY = ev.y - 34;
            tipAt = nowMs() + TIP_DELAY;
        }
        draw();
        return;
    }

    if (opt.grid)
    {
        int k = cellAt(ev.x, ev.y);
        bool button = onButton(ev.x, ev.y);
        if (k == hovered && button == overButton) return;

        hovered = k;
        overButton = button;
        if (k >= 0)
        {
            selected = k;
            runTyped = false;
        }
        hideTip();
        if (k >= 0 && !appAt(results[k]).comment.empty())
        {
            tipText = appAt(results[k]).comment;
            tipX = ev.x + 10;
            tipY = ev.y + 22;
            tipAt = nowMs() + TIP_DELAY;
        }
        else if (button)
        {
            tipText = "Logout";
            tipX = ev.x - 50;
            tipY = ev.y - 34;
            tipAt = nowMs() + TIP_DELAY;
        }
        draw();
        return;
    }

    int row = (ev.y - LIST_Y) / rowH;
    if (ev.x >= 0 && ev.x < winW && ev.y >= LIST_Y && row < visible() && first + row != selected)
    {
        selected = first + row;
        draw();
    }
}

/* ---- the Start style ---- */

static std::string trimmed(const std::string &s)
{
    size_t from = s.find_first_not_of(" \t"), to = s.find_last_not_of(" \t");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}

/* what can be chosen, and how it is laid out, for the view that is showing */
void Launcher::buildStart()
{
    entries.clear();
    rows.clear();
    pinnedCount = 0;
    rowFirst = 0;
    selected = 0;
    listTop = query.empty() ? S_GRID_Y : S_HEAD_Y - 6;
    listH = barTop - 8 - listTop;

    if (!query.empty())
    {
        entries = results;
        if (entries.empty()) return;
        Row best = { ROW_HEAD, -1, S_HEAD_ROW, "Best match" };
        rows.push_back(best);
        Row top = { ROW_BIG, 0, S_BIG_ROW, "" };
        rows.push_back(top);
        for (int pass = 0; pass < 2; pass++) /* applications, then documents */
        {
            bool started = false;
            for (size_t i = 1; i < entries.size(); i++)
            {
                bool file = appAt(entries[i]).id.compare(0, 5, "file:") == 0;
                if (file != (pass == 1)) continue;
                if (!started)
                {
                    Row head = { ROW_HEAD, -1, S_HEAD_ROW, pass ? "Documents" : "Apps" };
                    rows.push_back(head);
                    started = true;
                }
                Row r = { file ? ROW_FILE : ROW_APP, (int)i, S_ROW_H, "" };
                rows.push_back(r);
            }
        }
        return;
    }

    if (allApps)
    {
        char letter = 0;
        for (size_t i = 0; i < apps.size(); i++)
        {
            char l = apps[i].name.empty() ? '#' : apps[i].name[0];
            l = (l >= 'a' && l <= 'z') ? l - 32 : (l >= 'A' && l <= 'Z') ? l : '#';
            if (l != letter)
            {
                letter = l;
                Row h = { ROW_HEAD, -1, S_HEAD_ROW, std::string(1, l) };
                rows.push_back(h);
            }
            entries.push_back(i);
            Row r = { ROW_APP, (int)i, S_ROW_H, "" };
            rows.push_back(r);
        }
        return;
    }

    std::vector<int> pins = computePins();
    /* only the rows that fit above the bottom bar */
    size_t room = S_COLS * std::max(0, std::min(3, (barTop - 4 - S_GRID_Y) / S_CELL_H));
    if (pins.size() > room) pins.resize(room);
    entries = pins;
    pinnedCount = pins.size();

    /* recommended: the applications started last, and the documents used last
     * (at least half of the places are for applications) */
    int slots = recRows * 2;
    std::vector<int> started;
    std::vector<std::string> recent = loadRecent(opt.recentFile());
    for (size_t i = 0; i < recent.size() && (int)started.size() < slots; i++)
        for (size_t a = 0; a < apps.size(); a++)
            if (apps[a].id == recent[i])
            {
                started.push_back(a);
                break;
            }
    std::vector<FileHit> docs;
    if (opt.files && slots > 0)
        docs = recentFiles(slots);
    int takeApps = std::min((int)started.size(), std::max(slots - (int)docs.size(), slots / 2));
    int takeDocs = std::min((int)docs.size(), slots - takeApps);
    for (int i = 0; i < takeApps; i++)
        entries.push_back(started[i]);
    for (int i = 0; i < takeDocs; i++)
    {
        entries.push_back(apps.size() + extra.size());
        extra.push_back(fileApp(docs[i]));
    }
}

int Launcher::entryRow(int entry) const
{
    for (size_t r = 0; r < rows.size(); r++)
        if (rows[r].type != ROW_HEAD && rows[r].entry == entry)
            return r;
    return -1;
}

/* the chosen entry, with the list scrolled to show it */
void Launcher::startEnsureVisible()
{
    if (homeView()) return;
    int r = entryRow(selected);
    if (r < 0) return;

    if (r < rowFirst)
    {
        rowFirst = r;
        if (rowFirst > 0 && rows[rowFirst - 1].type == ROW_HEAD) rowFirst--;
        return;
    }
    int sum = 0;
    for (int i = rowFirst; i <= r; i++) sum += rows[i].h;
    while (sum > listH && rowFirst < r)
        sum -= rows[rowFirst++].h;
}

void Launcher::startGoTo(int index)
{
    if (entries.empty()) return;
    runTyped = false;
    selected = std::max(0, std::min((int)entries.size() - 1, index));
    startEnsureVisible();
}

bool Launcher::startNavigate(KeySym sym)
{
    int n = entries.size(), P = pinnedCount, s = selected;
    bool nav = sym == XK_Left || sym == XK_Right || sym == XK_Up || sym == XK_Down
            || sym == XK_Page_Up || sym == XK_Page_Down || sym == XK_Home || sym == XK_End;
    if (!nav) return false;
    if (!n) return true;

    if (sym == XK_Home) { startGoTo(0); return true; }
    if (sym == XK_End) { startGoTo(n - 1); return true; }

    if (homeView())
    {
        if (sym == XK_Left) startGoTo(s - 1);
        else if (sym == XK_Right) startGoTo(s + 1);
        else if (sym == XK_Down)
        {
            if (s < P)
            {
                if (s + S_COLS < P) startGoTo(s + S_COLS);
                else if (n > P) startGoTo(P + std::min(n - P - 1, (s % S_COLS) / 3));
            }
            else if (s + 2 < n) startGoTo(s + 2);
        }
        else if (sym == XK_Up)
        {
            if (s >= P)
            {
                if (s - 2 >= P) startGoTo(s - 2);
                else if (P > 0)
                {
                    int lastRow = (P - 1) / S_COLS * S_COLS;
                    startGoTo(std::min(P - 1, lastRow + (s - P) * 3));
                }
            }
            else if (s - S_COLS >= 0) startGoTo(s - S_COLS);
        }
        return true;
    }

    if (sym == XK_Up) startGoTo(s - 1);
    else if (sym == XK_Down) startGoTo(s + 1);
    else if (sym == XK_Page_Up) startGoTo(s - 8);
    else if (sym == XK_Page_Down) startGoTo(s + 8);
    return true;
}

/* the first row that still lets the list fill its space */
int Launcher::maxFirst() const
{
    int sum = 0, r = rows.size();
    while (r > 0 && sum + rows[r - 1].h <= listH) sum += rows[--r].h;
    return r;
}

int Launcher::listTotal() const
{
    int sum = 0;
    for (size_t r = 0; r < rows.size(); r++) sum += rows[r].h;
    return sum;
}

/* ---- the scroll bar ---- */

/* where it is and what it shows; false when everything fits */
bool Launcher::scrollbar(Scrollbar &bar) const
{
    if (opt.start)
    {
        if (homeView()) return false;
        bar.x = winW - 15;
        bar.y = listTop;
        bar.h = listH;
        bar.total = listTotal(); /* pixels, as rows differ in height */
        bar.page = listH;
        bar.pos = 0;
        for (int r = 0; r < rowFirst && r < (int)rows.size(); r++) bar.pos += rows[r].h;
        if (rowFirst >= maxFirst()) bar.pos = bar.total - bar.page; /* the end is the end */
    }
    else if (opt.grid)
    {
        bar.x = winW - Scrollbar::WIDTH - 1;
        bar.y = gridY;
        bar.h = gridH;
        bar.total = totalRows();
        bar.page = rowsShown;
        bar.pos = first;
    }
    else
    {
        bar.x = winW - Scrollbar::WIDTH;
        bar.y = LIST_Y;
        bar.h = visible() * rowH - 2;
        bar.total = results.size();
        bar.page = visible();
        bar.pos = first;
    }
    return bar.page > 0 && bar.total > bar.page && bar.h > 2 * Scrollbar::ARROW;
}

void Launcher::drawBar(Canvas &c)
{
    Scrollbar bar;
    if (scrollbar(bar))
        bar.draw(c, barOpen, barHeld != Scrollbar::NONE ? barHeld : barOver, barHeld != Scrollbar::NONE);
}

void Launcher::resetBar()
{
    barOpen = false;
    barOver = barHeld = Scrollbar::NONE;
    closeAt = repeatAt = 0;
}

/* the list style: the first result shown moves, the choice stays on screen */
void Launcher::scrollList(int by)
{
    int rows = visible();
    runTyped = false;
    first = std::max(0, std::min(std::max(0, (int)results.size() - rows), first + by));
    selected = std::max(first, std::min(first + rows - 1, selected));
}

/* scroll to a position in the units of the bar; the direction of travel makes
 * sure that rows taller than a step are still passed */
void Launcher::setScroll(int pos, int direction)
{
    if (opt.start)
    {
        int r = 0, at = 0; /* the first row that starts at or after pos */
        while (r < (int)rows.size() && at < pos) at += rows[r++].h;
        if (r == rowFirst) r += direction;
        startScroll(std::max(0, std::min(maxFirst(), r)) - rowFirst);
    }
    else if (opt.grid)
        scroll(pos - first);
    else
        scrollList(pos - first);
}

/* an arrow moves by a row, the track by a page */
void Launcher::barStep(Scrollbar::Part part)
{
    Scrollbar bar;
    if (!scrollbar(bar)) return;
    int direction = part == Scrollbar::UP || part == Scrollbar::PAGE_UP ? -1 : 1;
    if (part == Scrollbar::PAGE_UP || part == Scrollbar::PAGE_DOWN)
        setScroll(bar.pos + direction * bar.page, direction);
    else if (opt.start)
        startScroll(direction);
    else
        setScroll(bar.pos + direction, direction);
}

/* the left button on the bar; false if it was somewhere else */
bool Launcher::barPress(XButtonEvent &ev)
{
    Scrollbar bar;
    if (!scrollbar(bar)) return false;
    Scrollbar::Part part = bar.part(ev.x, ev.y);
    if (part == Scrollbar::NONE) return false;

    barOpen = true;
    barOver = barHeld = part;
    hovered = -1;
    lastX = ev.x;
    lastY = ev.y;
    closeAt = 0;
    if (part == Scrollbar::THUMB)
    {
        int top, height;
        bar.thumb(top, height);
        grabbedAt = ev.y - top;
    }
    else
    {
        barStep(part);
        repeatAt = nowMs() + REPEAT_DELAY;
    }
    draw();
    return true;
}

/* true when the movement belongs to the bar */
bool Launcher::barMotion(XMotionEvent &ev)
{
    Scrollbar bar;
    if (!scrollbar(bar)) return false;

    if (barHeld == Scrollbar::THUMB)
    {
        int pos = bar.posAt(ev.y - grabbedAt);
        if (pos != bar.pos) setScroll(pos, 0);
        draw();
        return true;
    }
    Scrollbar::Part part = bar.part(ev.x, ev.y);
    if (barHeld != Scrollbar::NONE) return true; /* the repeating looks where it is */

    if (part != Scrollbar::NONE)
    {
        closeAt = 0;
        if (!barOpen || part != barOver)
        {
            barOpen = true;
            barOver = part;
            hovered = -1;
            overButton = overAll = overPower = false;
            hideTip();
            draw();
        }
        return true;
    }
    if (barOver != Scrollbar::NONE) /* it has just been left */
    {
        barOver = Scrollbar::NONE;
        closeAt = nowMs() + BAR_LINGER;
        draw();
    }
    return false;
}

void Launcher::barRelease(XButtonEvent &ev)
{
    if (ev.button != 1 || barHeld == Scrollbar::NONE) return;
    barHeld = Scrollbar::NONE;
    repeatAt = 0;
    Scrollbar bar;
    barOver = scrollbar(bar) ? bar.part(ev.x, ev.y) : Scrollbar::NONE;
    if (barOver == Scrollbar::NONE) closeAt = nowMs() + BAR_LINGER;
    draw();
}

/* whatever was waiting for its time: the tooltip and the scroll bar */
void Launcher::timers()
{
    long long now = nowMs();
    bool changed = false;
    if (tipAt && now >= tipAt)
    {
        tipAt = 0;
        tipShown = changed = true;
    }
    if (closeAt && now >= closeAt)
    {
        closeAt = 0;
        barOpen = false;
        changed = true;
    }
    if (repeatAt && now >= repeatAt)
    {
        repeatAt = now + REPEAT_EVERY;
        Scrollbar bar;
        /* only while the pointer is still on it: paging stops under the pointer */
        if (scrollbar(bar) && bar.part(lastX, lastY) == barHeld)
        {
            barStep(barHeld);
            changed = true;
        }
    }
    if (changed) draw();
}

/* the wheel in the lists: some rows; the chosen entry stays on screen */
void Launcher::startScroll(int by)
{
    if (homeView() || rows.empty()) return;
    runTyped = false;
    rowFirst = std::max(0, std::min(maxFirst(), rowFirst + by));

    int last = rowFirst, sum = 0;
    while (last < (int)rows.size() && sum + rows[last].h <= listH) sum += rows[last++].h;
    last = std::max(rowFirst, last - 1);

    int r = entryRow(selected);
    if (r < rowFirst)
    {
        for (int i = rowFirst; i < (int)rows.size(); i++)
            if (rows[i].type != ROW_HEAD) { selected = rows[i].entry; break; }
    }
    else if (r > last)
    {
        for (int i = last; i >= 0; i--)
            if (rows[i].type != ROW_HEAD) { selected = rows[i].entry; break; }
    }
}

bool Launcher::onAllButton(int x, int y) const
{
    return query.empty() && x >= winW - S_PADX - 92 && x < winW - S_PADX && y >= S_HEAD_Y
            && y < S_HEAD_Y + S_HEAD_H;
}

bool Launcher::onPowerButton(int x, int y) const
{
    return x >= winW - S_PADX - 36 && x < winW - S_PADX && y >= barTop + 14 && y < barTop + 50;
}

/* the entry under a point, or -1 */
int Launcher::startAt(int x, int y) const
{
    int inner = winW - 2 * S_PADX;
    if (x < S_PADX - 6 || x >= winW - S_PADX + 6) return -1;

    if (homeView())
    {
        int cw = inner / S_COLS;
        if (y >= S_GRID_Y && y < S_GRID_Y + 3 * S_CELL_H && x >= S_PADX && x < S_PADX + cw * S_COLS)
        {
            int k = (y - S_GRID_Y) / S_CELL_H * S_COLS + (x - S_PADX) / cw;
            return k < pinnedCount ? k : -1;
        }
        int top = recY + S_HEAD_H + 8;
        if (y >= top && y < top + recRows * S_REC_H && x >= S_PADX)
        {
            int k = pinnedCount + (y - top) / S_REC_H * 2 + std::min(1, (x - S_PADX) / (inner / 2));
            return k < (int)entries.size() ? k : -1;
        }
        return -1;
    }

    int yy = listTop;
    for (size_t r = rowFirst; r < rows.size() && yy < listTop + listH; r++)
    {
        if (y >= yy && y < yy + rows[r].h)
            return rows[r].type == ROW_HEAD ? -1 : rows[r].entry;
        yy += rows[r].h;
    }
    return -1;
}

void Launcher::drawStart()
{
    Canvas &c = canvas;
    c.reset(winW, winH);
    c.rect(0, 0, winW, winH, opt.background, painter.composited ? 8 : 0);
    int inner = winW - 2 * S_PADX;

    /* a fine light edge, as on the Windows menus */
    c.rect(8, 0, winW - 16, 1, 0x30ffffffU, 0);
    c.rect(8, winH - 1, winW - 16, 1, 0x30ffffffU, 0);
    c.rect(0, 8, 1, winH - 16, 0x30ffffffU, 0);
    c.rect(winW - 1, 8, 1, winH - 16, 0x30ffffffU, 0);

    /* the search box, with a magnifier and a line of accent along its foot */
    c.rect(S_PADX, S_SEARCH_Y, inner, S_SEARCH_H, 0x1affffffU, S_SEARCH_H / 2);
    c.rect(S_PADX + 18, S_SEARCH_Y + S_SEARCH_H - 2, inner - 36, 2, 0xff60cdffU, 1);
    int mx = S_PADX + 22, my = S_SEARCH_Y + S_SEARCH_H / 2 - 2;
    for (int deg = 0; deg < 360; deg += 4)
        c.rect(mx + (int)floor(5.5 * cos(deg * 3.14159265 / 180) + 0.5),
               my + (int)floor(5.5 * sin(deg * 3.14159265 / 180) + 0.5), 2, 2, 0xc0ffffffU, 0);
    for (int k = 0; k < 5; k++)
        c.rect(mx + 4 + k, my + 4 + k, 2, 2, 0xc0ffffffU, 0);
    int tx = S_PADX + 44, ty = S_SEARCH_Y + (S_SEARCH_H - fontH) / 2;
    if (query.empty())
        font.draw(c, "Type here to search", tx, ty, 0x99ffffffU);
    else
        font.draw(c, fit(font, query, inner - 44 - 40), tx, ty, 0xffffffffU);
    int cw = 0, ch = 0;
    if (!query.empty()) font.size(fit(font, query, inner - 44 - 40), cw, ch);
    c.rect(std::min(tx + cw, S_PADX + inner - 40), ty, 1, fontH, 0xffffffffU, 0);
    if (!query.empty())
        drawGlyph(c, CANCEL, S_PADX + inner - 22, S_SEARCH_Y + S_SEARCH_H / 2, 12, 0xb0ffffffU);

    int n = entries.size();
    int headTextY = S_HEAD_Y + (S_HEAD_H - fontH) / 2;

    if (homeView())
    {
        font.draw(c, "Pinned", S_PADX + 4, headTextY, 0xffffffffU);
        c.rect(winW - S_PADX - 92, S_HEAD_Y, 92, S_HEAD_H, overAll ? 0x2effffffU : 0x1affffffU, 5);
        int aw = 0, ah = 0;
        smallFont.size("All apps  >", aw, ah);
        smallFont.draw(c, "All apps  >", winW - S_PADX - 92 + (92 - aw) / 2, S_HEAD_Y + (S_HEAD_H - ah) / 2,
                0xffffffffU);

        int cellW = inner / S_COLS;
        for (int i = 0; i < pinnedCount; i++)
        {
            const App &app = appAt(entries[i]);
            int x = S_PADX + (i % S_COLS) * cellW, y = S_GRID_Y + (i / S_COLS) * S_CELL_H;
            bool lifted = dragMoved && i == dragFrom;
            if (dragMoved && i == dropAt && i != dragFrom) /* where it would land */
            {
                c.rect(x + 2, y + 2, cellW - 4, S_CELL_H - 4, 0x30ffffffU, 6);
                c.rect(x + 1, y + 12, 3, S_CELL_H - 24, 0xff60cdffU, 1);
            }
            else if (i == selected && !dragMoved)
                c.rect(x + 2, y + 2, cellW - 4, S_CELL_H - 4, 0x2effffffU, 6);
            else if (i == hovered && !dragMoved)
                c.rect(x + 2, y + 2, cellW - 4, S_CELL_H - 4, 0x16ffffffU, 6);

            const Bitmap &icon = iconOf(entries[i]);
            int ix = x + (cellW - opt.iconSize) / 2, iy = y + 12;
            if (icon.empty())
                c.rect(ix, iy, opt.iconSize, opt.iconSize, 0x30ffffffU, opt.iconSize / 5);
            else
                c.image(icon, ix + (opt.iconSize - icon.w) / 2, iy + (opt.iconSize - icon.h) / 2,
                        icon.w, icon.h, lifted ? 70 : 255);
            std::string label = fit(font, app.name, cellW - 10);
            int lw = 0, lh = 0;
            font.size(label, lw, lh);
            font.draw(c, label, x + (cellW - lw) / 2, iy + opt.iconSize + 8, lifted ? 0x70e8e8e8U : 0xffe8e8e8U);
        }

        if (recRows)
            font.draw(c, "Recommended", S_PADX + 4, recY + (S_HEAD_H - fontH) / 2, 0xffffffffU);
        int recCount = n - pinnedCount;
        if (recRows && !recCount)
            smallFont.draw(c, "Apps you start and documents you open appear here.", S_PADX + 4, recY + S_HEAD_H + 12, 0x99ffffffU);
        int half = inner / 2, top = recY + S_HEAD_H + 8;
        for (int j = 0; j < recCount; j++)
        {
            int i = pinnedCount + j;
            const App &app = appAt(entries[i]);
            int x = S_PADX + (j % 2) * half, y = top + (j / 2) * S_REC_H;
            if (i == selected)
                c.rect(x + 2, y + 2, half - 4, S_REC_H - 4, 0x2effffffU, 6);
            else if (i == hovered)
                c.rect(x + 2, y + 2, half - 4, S_REC_H - 4, 0x16ffffffU, 6);

            const Bitmap &icon = iconOf(entries[i]);
            int iy = y + (S_REC_H - opt.iconSize) / 2;
            if (icon.empty())
                c.rect(x + 12, iy, opt.iconSize, opt.iconSize, 0x30ffffffU, 6);
            else
                c.image(icon, x + 12 + (opt.iconSize - icon.w) / 2, iy + (opt.iconSize - icon.h) / 2,
                        icon.w, icon.h, 255);
            int textX = x + 12 + opt.iconSize + 12;
            font.draw(c, fit(font, app.name, half - (textX - x) - 10), textX, y + 7, 0xffffffffU);
            smallFont.draw(c, app.id.compare(0, 5, "file:") == 0 ? fit(smallFont, app.comment, half - (textX - x) - 10)
                    : std::string("Recently used"), textX, y + 7 + fontH + 2, 0xffa8a8a8U);
        }
    }
    else
    {
        if (query.empty()) /* all apps: with a way back */
        {
            font.draw(c, "All apps", S_PADX + 4, headTextY, 0xffffffffU);
            c.rect(winW - S_PADX - 92, S_HEAD_Y, 92, S_HEAD_H, overAll ? 0x2effffffU : 0x1affffffU, 5);
            int aw = 0, ah = 0;
            smallFont.size("<  Back", aw, ah);
            smallFont.draw(c, "<  Back", winW - S_PADX - 92 + (92 - aw) / 2, S_HEAD_Y + (S_HEAD_H - ah) / 2,
                    0xffffffffU);
        }
        else if (calcOn)
            drawCalcCard(c);
        else if (!n)
        {
            std::string text = "Nothing found. Enter runs it as a command.";
            int tw = 0, th = 0;
            font.size(text, tw, th);
            font.draw(c, text, (winW - tw) / 2, listTop + 60, 0x99ffffffU);
        }

        int y = listTop;
        int bottom = listTop + listH;
        for (size_t r = rowFirst; r < rows.size(); r++)
        {
            const Row &row = rows[r];
            if (y + row.h > bottom) break;
            if (row.type == ROW_HEAD)
            {
                font.draw(c, row.text, S_PADX + 4, y + (row.h - fontH) / 2 + 4, 0xffffffffU);
            }
            else
            {
                const App &app = appAt(entries[row.entry]);
                bool big = row.type == ROW_BIG;
                unsigned int fill = row.entry == marked() ? 0x2effffffU
                        : row.entry == hovered ? 0x1cffffffU : big ? 0x12ffffffU : 0;
                if (fill) c.rect(S_PADX, y, inner, row.h - (big ? 6 : 2), fill, 6);

                const Bitmap &icon = iconOf(entries[row.entry]);
                int iy = y + (row.h - (big ? 6 : 2) - opt.iconSize) / 2, ix = S_PADX + (big ? 18 : 12);
                if (icon.empty())
                    c.rect(ix, iy, opt.iconSize, opt.iconSize, 0x30ffffffU, 6);
                else
                    c.image(icon, ix + (opt.iconSize - icon.w) / 2, iy + (opt.iconSize - icon.h) / 2,
                            icon.w, icon.h, 255);
                int textX = ix + opt.iconSize + 14, maxW = inner - (textX - S_PADX) - 14;
                if (big)
                {
                    bool isFile = app.id.compare(0, 5, "file:") == 0, isPower = app.id.compare(0, 6, "power:") == 0;
                    font.draw(c, fit(font, app.name, maxW), textX, y + 14, 0xffffffffU);
                    smallFont.draw(c, fit(smallFont, isFile ? app.comment : isPower ? "Power screen" : "App", maxW),
                            textX, y + 14 + fontH + 3, 0xffa8a8a8U);
                }
                else if (row.type == ROW_FILE) /* the name, and the folder under it */
                {
                    int ny = y + (row.h - 2 - (fontH + 1 + smallH)) / 2;
                    font.draw(c, fit(font, app.name, maxW), textX, ny, 0xffffffffU);
                    smallFont.draw(c, fit(smallFont, app.comment, maxW), textX, ny + fontH + 1, 0xffa8a8a8U);
                }
                else
                    font.draw(c, fit(font, app.name, maxW), textX, y + (row.h - 2 - fontH) / 2, 0xffffffffU);
            }
            y += row.h;
        }
    }

    drawBar(c);

    /* the bottom: who is using it, and the power button */
    if (painter.composited) /* keep the rounded corners clear */
    {
        c.rect(8, barTop, winW - 16, S_BAR_H, 0x30000000U, 0);
        c.rect(0, barTop, winW, S_BAR_H - 8, 0x30000000U, 0);
    }
    else
        c.rect(0, barTop, winW, S_BAR_H, 0x30000000U, 0);
    c.rect(0, barTop, winW, 1, 0x1affffffU, 0);
    int ay = barTop + (S_BAR_H - 32) / 2;
    c.rect(S_PADX + 4, ay, 32, 32, 0x40ffffffU, 16);
    if (!user.empty())
    {
        std::string letter(1, (user[0] >= 'a' && user[0] <= 'z') ? user[0] - 32 : user[0]);
        int lw = 0, lh = 0;
        font.size(letter, lw, lh);
        font.draw(c, letter, S_PADX + 4 + (32 - lw) / 2, ay + (32 - lh) / 2, 0xffffffffU);
        font.draw(c, fit(font, user, inner - 140), S_PADX + 4 + 32 + 12, barTop + (S_BAR_H - fontH) / 2,
                0xffffffffU);
    }
    c.rect(winW - S_PADX - 36, barTop + 14, 36, 36, overPower ? 0x2effffffU : 0, 6);
    drawGlyph(c, POWEROFF, winW - S_PADX - 18, barTop + 32, 18, 0xffffffffU);

    /* a pin being dragged, and the menu of a right click */
    if (dragMoved && dragFrom >= 0 && dragFrom < (int)entries.size())
    {
        const Bitmap &icon = iconOf(entries[dragFrom]);
        if (icon.empty())
            c.rect(dragX - opt.iconSize / 2, dragY - opt.iconSize / 2, opt.iconSize, opt.iconSize,
                    0x60ffffffU, opt.iconSize / 5);
        else
            c.image(icon, dragX - icon.w / 2, dragY - icon.h / 2, icon.w, icon.h, 210);
    }
    if (menuOpen) drawMenu(c);

    /* what the pointer rests on */
    if (tipShown && !tipText.empty())
    {
        std::string text = fit(font, tipText, 400);
        int tw = 0, th = 0;
        font.size(text, tw, th);
        int bw = tw + 20, bh = th + 12;
        int bx = std::max(2, std::min(tipX, winW - bw - 2)), by = std::max(2, std::min(tipY, winH - bh - 2));
        c.rect(bx, by, bw, bh, 0xf4101014U, 6);
        c.rect(bx, by, bw, 1, 0x30ffffffU, 0);
        font.draw(c, text, bx + 10, by + 6, 0xfff0f0f0U);
    }

    painter.present(win, c, 0, winH, winX, winY, true);
}

/* ---- more than applications: sums, power words, files ---- */

/* what the search box holds that is not only the name of an application */
void Launcher::addExtras()
{
    extra.clear();
    calcOn = false;
    if (query.empty()) return;

    if (calculate(query, calcText))
    {
        calcOn = true;
        results.clear(); /* only the sum is shown */
        return;
    }

    /* words for the power screen: Enter opens it with that choice made */
    std::string low = lowerCase(trimmed(query));
    if (low.size() >= 3)
    {
        static const struct { const char *word; int choice; } words[] = {
            { "power", 0 }, { "logout", 1 }, { "log out", 1 }, { "logoff", 1 }, { "sign out", 1 },
            { "signout", 1 }, { "reboot", 2 }, { "restart", 2 }, { "shutdown", 3 }, { "shut down", 3 },
            { "poweroff", 3 }, { "power off", 3 }, { "suspend", 4 }, { "sleep", 4 } };
        static const char *const labels[] = { "Power options", "Log out", "Restart", "Shut down", "Sleep" };
        bool seen[5] = { false, false, false, false, false };
        std::vector<int> front, back;
        for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++)
        {
            std::string w = words[i].word;
            int c = words[i].choice;
            if (seen[c] || w.compare(0, low.size(), low) != 0) continue;
            seen[c] = true;

            App a;
            char id[16];
            snprintf(id, sizeof(id), "power:%d", c);
            a.id = id;
            a.name = labels[c];
            a.nameLow = lowerCase(a.name);
            a.comment = "Power screen";
            int index = apps.size() + extra.size();
            extra.push_back(a);
            (w.size() == low.size() ? front : back).push_back(index); /* the whole word: best match */
        }
        results.insert(results.begin(), front.begin(), front.end());
        results.insert(results.end(), back.begin(), back.end());
    }

    if (opt.files && query.size() >= 2)
    {
        std::vector<FileHit> hits = searchFiles(query, opt.fileDirs, 8);
        for (size_t i = 0; i < hits.size(); i++)
        {
            results.push_back(apps.size() + extra.size());
            extra.push_back(fileApp(hits[i]));
        }
    }
}

void Launcher::drawCalcCard(Canvas &c)
{
    int inner = winW - 2 * S_PADX, y = listTop + 10;
    c.rect(S_PADX, y, inner, 92, 0x14ffffffU, 8);
    smallFont.draw(c, fit(smallFont, query, inner - 40), S_PADX + 20, y + 14, 0xffa8a8a8U);
    font.draw(c, fit(font, "= " + calcText, inner - 40), S_PADX + 20, y + 14 + smallH + 8, 0xffffffffU);
    smallFont.draw(c, "Press Enter to copy the result", S_PADX + 20, y + 92 - smallH - 12, 0xff9a9a9aU);
}

/* ---- pinned applications ---- */

/* the list from the pinned file, else from the settings, else the ones used most */
std::vector<int> Launcher::computePins() const
{
    std::vector<int> pins;
    std::vector<std::string> ids;
    if (loadPinned(opt.pinnedFile(), ids))
    {
        for (size_t k = 0; k < ids.size(); k++)
            for (size_t i = 0; i < apps.size(); i++)
                if (apps[i].id == ids[k])
                {
                    if (std::find(pins.begin(), pins.end(), (int)i) == pins.end()) pins.push_back(i);
                    break;
                }
    }
    else if (!opt.pinned.empty())
    {
        for (size_t from = 0; from <= opt.pinned.size(); )
        {
            size_t to = opt.pinned.find(',', from);
            if (to == std::string::npos) to = opt.pinned.size();
            std::string word = trimmed(opt.pinned.substr(from, to - from));
            from = to + 1;
            if (word.empty()) continue;
            std::string low = lowerCase(word);
            for (size_t i = 0; i < apps.size(); i++)
                if (apps[i].id == word || apps[i].id == word + ".desktop" || apps[i].nameLow == low)
                {
                    pins.push_back(i);
                    break;
                }
        }
    }
    else
    {
        std::vector<std::pair<int, int> > used;
        for (size_t i = 0; i < apps.size(); i++)
        {
            std::map<std::string, int>::const_iterator h = history.find(apps[i].id);
            if (h != history.end()) used.push_back(std::make_pair(-h->second, (int)i));
        }
        std::sort(used.begin(), used.end());
        for (size_t i = 0; i < used.size(); i++)
            pins.push_back(used[i].second);
        for (size_t i = 0; i < apps.size() && (int)pins.size() < MAX_PINS; i++)
            if (std::find(pins.begin(), pins.end(), (int)i) == pins.end())
                pins.push_back(i);
    }
    if ((int)pins.size() > MAX_PINS) pins.resize(MAX_PINS);
    return pins;
}

/* from now on the list is the one in the pinned file */
void Launcher::savePins(const std::vector<int> &pins)
{
    std::vector<std::string> ids;
    for (size_t i = 0; i < pins.size(); i++)
        ids.push_back(apps[pins[i]].id);
    savePinned(opt.pinnedFile(), ids);
}

void Launcher::pinApp(int app)
{
    std::vector<int> pins = computePins();
    if (std::find(pins.begin(), pins.end(), app) != pins.end() || (int)pins.size() >= MAX_PINS) return;
    pins.push_back(app);
    savePins(pins);
    if (homeView()) refresh();
}

void Launcher::unpinApp(int app)
{
    std::vector<int> pins = computePins();
    pins.erase(std::remove(pins.begin(), pins.end(), app), pins.end());
    savePins(pins);
    if (homeView()) refresh();
}

void Launcher::movePin(int from, int to)
{
    std::vector<int> pins = computePins();
    if (from < 0 || to < 0 || from >= (int)pins.size() || to >= (int)pins.size() || from == to) return;
    int moved = pins[from];
    pins.erase(pins.begin() + from);
    pins.insert(pins.begin() + to, moved);
    savePins(pins);
    refresh();
    selected = std::min(to, std::max(0, pinnedCount - 1));
}

/* the pinned cell under a point; past the last one counts as the last */
int Launcher::pinCellAt(int x, int y) const
{
    int cw = (winW - 2 * S_PADX) / S_COLS;
    if (!homeView() || pinnedCount == 0 || y < S_GRID_Y || y >= S_GRID_Y + 3 * S_CELL_H || x < S_PADX
            || x >= S_PADX + cw * S_COLS)
        return -1;
    return std::min((y - S_GRID_Y) / S_CELL_H * S_COLS + (x - S_PADX) / cw, pinnedCount - 1);
}

/* the button comes up: a click, or the end of a drag */
bool Launcher::dragRelease(XButtonEvent &ev)
{
    if (ev.button != 1 || dragFrom < 0) return false;
    int from = dragFrom, to = dropAt;
    bool moved = dragMoved;
    dragFrom = -1;
    dragMoved = false;
    dropAt = -1;
    if (!moved)
        launch(from);
    else
    {
        if (to >= 0) movePin(from, to);
        draw();
    }
    return true;
}

/* ---- the menu of a right click ---- */

void Launcher::openMenu(int app, int x, int y)
{
    std::vector<int> pins = computePins();
    menuPinned = std::find(pins.begin(), pins.end(), app) != pins.end();
    menuFull = !menuPinned && (int)pins.size() >= MAX_PINS;
    menuApp = app;
    menuOpen = true;
    menuHot = -1;
    menuX = std::max(2, std::min(x, winW - MENU_W - 2));
    menuY = std::max(2, std::min(y, winH - 2 * MENU_ITEM - 12));
    hideTip();
}

void Launcher::drawMenu(Canvas &c)
{
    int h = 2 * MENU_ITEM + 8;
    c.rect(menuX - 1, menuY - 1, MENU_W + 2, h + 2, 0x40ffffffU, 9);
    c.rect(menuX, menuY, MENU_W, h, 0xfa2b2b30U, 8);
    const char *labels[2] = { "Open", menuPinned ? "Unpin from Start" : menuFull ? "Start is full" : "Pin to Start" };
    for (int i = 0; i < 2; i++)
    {
        int y = menuY + 4 + i * MENU_ITEM;
        bool dim = i == 1 && menuFull;
        if (i == menuHot && !dim)
            c.rect(menuX + 4, y, MENU_W - 8, MENU_ITEM - 2, 0x24ffffffU, 5);
        font.draw(c, labels[i], menuX + 16, y + (MENU_ITEM - 2 - fontH) / 2, dim ? 0x66ffffffU : 0xffffffffU);
    }
}

int Launcher::menuItemAt(int x, int y) const
{
    if (x < menuX || x >= menuX + MENU_W || y < menuY + 4 || y >= menuY + 4 + 2 * MENU_ITEM) return -1;
    return (y - menuY - 4) / MENU_ITEM;
}

/* any click closes the menu; one on an item does it */
bool Launcher::menuButton(XButtonEvent &ev)
{
    int item = ev.button == 1 ? menuItemAt(ev.x, ev.y) : -1, app = menuApp;
    menuOpen = false;
    if (item == 0)
        launchApp(app);
    else if (item == 1 && !menuFull)
    {
        if (menuPinned) unpinApp(app);
        else pinApp(app);
    }
    if (!done) draw();
    return true;
}

void Launcher::menuMotion(XMotionEvent &ev)
{
    int item = menuItemAt(ev.x, ev.y);
    if (item == menuHot) return;
    menuHot = item;
    draw();
}

int Launcher::run()
{
    painter.open();
    dpy = painter.display;
    quitAtom = atom(dpy, "_WLAUNCH_QUIT");
    runningAtom = atom(dpy, "_WLAUNCH_WINDOW");
    if (toggleRunning()) return 0;

    painter.checkCompositor();
    setupFonts();
    if (!font.loaded())
    {
        std::cout << "No font found; set font in " << opt.settingsFile() << std::endl;
        return 1;
    }

    if (!opt.iconSize) opt.iconSize = opt.grid && !opt.start ? 48 : 32;
    if (opt.start) opt.iconSize = std::min(opt.iconSize, 48); /* the rows have a fixed height */
    if (!opt.backgroundSet) opt.background = opt.start ? 0xf2202024U : 0xf0202020U;
    if (opt.start)
    {
        const char *name = getenv("USER");
        struct passwd *pw = (name && *name) ? NULL : getpwuid(getuid());
        user = name && *name ? name : pw ? pw->pw_name : "";
    }
    apps = scanApps();
    history = loadHistory(opt.historyFile());
    rowH = opt.iconSize + 14;

    win = painter.createWindow(opt.width ? opt.width : 600, 100, true);
    XSelectInput(dpy, win, ExposureMask | KeyPressMask | ButtonPressMask | PointerMotionMask);
    XChangeProperty(dpy, painter.root, runningAtom, XA_WINDOW, 32, PropModeReplace,
            (unsigned char *)&win, 1);

    setlocale(LC_CTYPE, "");
    if (XSupportsLocale() && XSetLocaleModifiers("") && (xim = XOpenIM(dpy, NULL, NULL, NULL)))
        xic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                XNClientWindow, win, XNFocusWindow, win, NULL);

    refresh();
    XMapRaised(dpy, win);

    /* all keys and clicks come here until it closes */
    bool grabbed = false;
    for (int i = 0; i < 40 && !grabbed; i++)
    {
        grabbed = XGrabKeyboard(dpy, win, True, GrabModeAsync, GrabModeAsync, CurrentTime)
                == GrabSuccess;
        if (!grabbed) usleep(25000);
    }
    if (!grabbed)
        std::cout << "Couldn't take the keyboard" << std::endl;
    XGrabPointer(dpy, win, True, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
    XSetInputFocus(dpy, win, RevertToParent, CurrentTime);

    while (!done)
    {
        if (!XPending(dpy))
        {
            /* nothing to do: sleep until an event, or until something is due */
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(dpy), &fds);
            struct timeval tv, *wait = NULL;
            long long due = 0;
            const long long waiting[] = { tipAt, closeAt, repeatAt };
            for (int i = 0; i < 3; i++)
                if (waiting[i] && (!due || waiting[i] < due)) due = waiting[i];
            if (due)
            {
                long long ms = due - nowMs();
                if (ms <= 0)
                {
                    timers();
                    continue;
                }
                tv.tv_sec = ms / 1000;
                tv.tv_usec = (ms % 1000) * 1000;
                wait = &tv;
            }
            select(ConnectionNumber(dpy) + 1, &fds, NULL, NULL, wait);
            continue;
        }

        XEvent ev;
        XNextEvent(dpy, &ev);
        if (XFilterEvent(&ev, None)) continue;

        switch (ev.type)
        {
        case Expose:
            if (ev.xexpose.count) break;
            painter.invalidate();
            draw();
            break;
        case KeyPress: key(ev.xkey); break;
        case ButtonPress: button(ev.xbutton); break;
        case MotionNotify:
            /* when the pointer is ahead of the drawing, skip to where it is now */
            while (XEventsQueued(dpy, QueuedAfterReading))
            {
                XEvent next;
                XPeekEvent(dpy, &next);
                if (next.type != MotionNotify) break;
                XNextEvent(dpy, &ev);
            }
            motion(ev.xmotion);
            break;
        case ButtonRelease:
            if (!dragRelease(ev.xbutton)) barRelease(ev.xbutton);
            break;
        case ClientMessage:
            if ((Atom)ev.xclient.message_type == quitAtom) done = true;
            break;
        }
    }

    XDeleteProperty(dpy, painter.root, runningAtom);
    XUngrabKeyboard(dpy, CurrentTime);
    XUngrabPointer(dpy, CurrentTime);
    XDestroyWindow(dpy, win);
    XSync(dpy, False);
    return 0;
}

static void usage()
{
    std::cout << "Usage: wlaunch [--config FOLDER]\n"
                 "  --config FOLDER   settings and history folder (default ~/.config/wlaunch)\n"
                 "  --search WORDS    print what WORDS would find, without opening a window\n"
                 "  --power           the logout, reboot, poweroff and suspend screen\n"
                 "  --help, --version\n"
                 "Starting it again while it is open closes it.\n";
}

int main(int argc, char **argv)
{
    Options opt;
    opt.configDir = configDir();
    bool printOnly = false, powerOnly = false;
    std::string words;

    for (int i = 1; i < argc; i++)
    {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--version" || a == "-v") { std::cout << "wlaunch " << VERSION << std::endl; return 0; }
        else if (a == "--config" && i + 1 < argc) opt.configDir = argv[++i];
        else if (a.compare(0, 9, "--config=") == 0) opt.configDir = a.substr(9);
        else if (a == "--power" || a == "--session") powerOnly = true;
        else if (a == "--search") { printOnly = true; if (i + 1 < argc) words = argv[++i]; }
        else
        {
            std::cout << "Unknown option: " << a << std::endl;
            usage();
            return 1;
        }
    }
    loadSettings(opt.settingsFile(), opt);

    if (printOnly)
    {
        std::vector<App> apps = scanApps();
        std::vector<int> found = search(apps, words, loadHistory(opt.historyFile()));
        for (size_t i = 0; i < found.size() && i < 30; i++)
            std::cout << apps[found[i]].name << "\t" << apps[found[i]].id << std::endl;
        return 0;
    }

    try
    {
        if (powerOnly) return runPower(opt);

        bool power = false;
        int code, choice = 0;
        {
            Launcher launcher(opt);
            code = launcher.run();
            power = launcher.wantsPower();
            choice = launcher.powerPick();
        }
        /* the logout button, or a word such as "shutdown": the same as running wlaunch --power */
        return power ? runPower(opt, choice) : code;
    }
    catch (const char *message)
    {
        std::cout << message << std::endl;
        return 1;
    }
}
