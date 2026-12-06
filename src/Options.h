#ifndef _OPTIONS_H_
#define _OPTIONS_H_

#include <string>

struct Options
{
    bool grid;          /* icons in a grid, as dlauncher */
    bool start;         /* like the Windows 11 Start menu */
    int width, height;  /* of the window, pixels; 0: 750 x 600 for the grid, 600 wide for the list */
    int columns;        /* grid */
    int rows;           /* list: most results shown at once */
    int iconSize;       /* 0: 48 for the grid, 32 for the list */
    int top;            /* distance from the top of the screen, percent */
    unsigned int background; /* 0xAARRGGBB */
    bool backgroundSet;
    std::string font;   /* "/path/to/font/size", the file without .ttf */
    /* what the power screen runs, as in the program it replaces */
    std::string cmdLogout, cmdReboot, cmdPoweroff, cmdSuspend;
    std::string pinned; /* start: desktop ids or names, comma separated; empty: the most used */
    int margin;         /* start: space between the window and the panel below it */
    std::string configDir;
    bool files;         /* search files and recent documents too */
    std::string fileDirs; /* comma separated; empty: the user's Documents, Downloads, ... */

    Options() : grid(false), start(true), width(0), height(0), columns(5), rows(8), iconSize(0), top(25), background(0),
            backgroundSet(false), font("/usr/share/fonts/TTF/Inter/Inter-Medium/11"),
            cmdLogout("killall X & killall Xorg & killall Xorg.bin & killall labwc & "
                      "killall sway & killall weston &"),
            cmdReboot("wmreboot &"), cmdPoweroff("wmpoweroff &"), cmdSuspend("pm-suspend &"), margin(12), files(true) {}

    std::string settingsFile() const { return configDir + "/wlaunch.conf"; }
    std::string historyFile() const { return configDir + "/history"; }
    std::string recentFile() const { return configDir + "/recent"; }
    std::string pinnedFile() const { return configDir + "/pinned"; }
};

/* false if the file can't be read; mistakes in it are reported and skipped */
bool loadSettings(const std::string &file, Options &opt);

#endif
