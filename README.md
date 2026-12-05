# wlaunch

A small application launcher for X11, looking like the Windows 11 Start menu. A 700 by 720 window opens bottom-center, just above the panel: a search box on top, a grid of **Pinned** applications with an **All apps** button, a **Recommended** list of what you started last, and your name with a power button along the bottom. Type a few letters, press Enter.

It lists the applications from the `.desktop` files on your system, with their icons, and finds them as you type. It has no GTK or Qt dependency. The dlauncher-like window grid is available with `style = grid`, a plain one-column list with `style = list`.

## Requirements

A C++ compiler, make, pkg-config, libX11 and Imlib2.

| Distribution | Install |
|---|---|
| Debian, Ubuntu | `sudo apt install g++ make pkg-config libx11-dev libimlib2-dev` |
| Arch | `sudo pacman -S --needed base-devel libx11 imlib2` |
| Fedora | `sudo dnf install gcc-c++ make pkgconf-pkg-config libX11-devel imlib2-devel` |

## Build and install

```sh
make
sudo make install
wlaunch
```

`wlaunch` goes to `/usr/bin/`, and an example settings file to `/usr/share/doc/wlaunch/`. `PREFIX`, `BINDIR`, `DOCDIR` and `DESTDIR` can be overridden.

Bind it to a key in your window manager, for example in Openbox `rc.xml`:

```xml
<keybind key="A-space"><action name="Execute"><command>wlaunch</command></action></keybind>
```

Starting it while it is already open closes it, so the same key opens and closes it. A panel launcher button that runs `wlaunch` does the same.

## Using it

| Key or mouse | Action |
|---|---|
| Typing | Search; several words must all match |
| Enter, click on an icon | Start the chosen application and close |
| Enter with nothing found | Run what you typed as a shell command |
| Arrow keys | Move through the pinned apps, the recommended ones, or the list |
| Tab, Shift+Tab | Complete the typed word as a program on your `PATH`, one after another |
| Page Down, Page Up | Move by a screenful |
| Home, End | First or last result |
| Backspace, Ctrl+U, Ctrl+W | Edit the search |
| Ctrl+N, Ctrl+P | Move one row down or up |
| Mouse wheel | Scroll by a row |
| Resting the pointer on an icon | A tooltip with the application's comment |
| Click on the x in the entry | Clear the search |
| Click on All apps / Back | Show the alphabetical list of everything, or return |
| Click on the power button | Open the power screen, as `wlaunch --power` does |
| Escape | Back from All apps, otherwise close |
| Ctrl+C, click outside the window | Close |

### The Start style

With nothing typed: up to three rows of six **pinned** applications (set them with `pinned`; by default the ones you use most, then alphabetical order), then **Recommended**, the applications you started last (kept in `~/.config/wlaunch/recent`). Typing shows a **Best match** and the other matching **Apps**. **All apps** lists everything alphabetically with letter headings. A scroll bar appears at the right when a list is longer than the window; drag it, click it, or use the wheel. The window sits above the panel, using the work area the panel reserves.

In `style = grid`: the grid has five columns of 48 pixel icons with the name below, two lines at most, and a scroll bar when there are more rows than fit. The first result is chosen when you start, so Enter alone starts the first application; with nothing typed the grid is alphabetical. The pointer chooses what it moves over.

### Search

Letters can be spread out and still match: `ffx` finds Firefox, `vsc` finds Visual Studio Code. The first letter must start a word, so `fire` does not find LibreOffice. Matches in the name rank first, then the command, the generic name ("Web Browser"), keywords and the comment. Applications you start often move up. In the list style, with nothing typed, they come first. The counts are in `~/.config/wlaunch/history`.

### Which applications are listed

Every `.desktop` file in `$XDG_DATA_HOME/applications` (default `~/.local/share/applications`) and in each of `$XDG_DATA_DIRS` (default `/usr/local/share:/usr/share`), in subfolders too. A file in an earlier folder replaces one with the same name in a later folder, so you can override a system entry in your own folder. There are no categories.

These are left out:

- `NoDisplay=true` and `Hidden=true` entries
- entries that are not applications (links, directories)
- entries whose `TryExec` program is not installed
- entries with `OnlyShowIn` that doesn't list your desktop, or `NotShowIn` that does (the desktop is read from `XDG_CURRENT_DESKTOP`; if it is not set, `OnlyShowIn` entries are hidden)

Names, comments and keywords come in your language when the file has them. Applications with `Terminal=true` start in `$TERMINAL`, else `x-terminal-emulator`, else `xterm`. The codes for files and URLs in `Exec` (`%f`, `%U` and the like) are dropped.

### Icons

An icon given as a path is used as it is. A name is looked up in the `hicolor` theme and then in the other themes in `/usr/share/icons`, `~/.local/share/icons` and `~/.icons`, and in `/usr/share/pixmaps`, as PNG or XPM, in the size that fits best. Drawn (SVG) icons are tried last and work only if your Imlib2 can read them. Without an icon, a grey rounded square is drawn. 

## Settings

Optional. Copy `wlaunch.conf.example` to `~/.config/wlaunch/wlaunch.conf` (or `$XDG_CONFIG_HOME/wlaunch/`). One `key = value` per line, `#` starts a comment. Mistakes are reported on the terminal and skipped.

| Key | Meaning | Default |
|---|---|---|
| `style` | `start` (Windows 11), `grid` (as dlauncher) or `list` (one column) | `start` |
| `pinned` | Start: pinned apps, comma separated desktop ids or names, e.g. `firefox, Terminal, htop` | most used |
| `margin` | Start: space between the window and the panel, in pixels | `12` |
| `icon_size` | Icon size | `48` for the grid, `32` otherwise |
| `background` | Color and opacity, `0xAARRGGBB` | `0xf2202024` (start), `0xf0202020` |
| `width`, `height` | Window size in pixels | `700` by `720` for start, `750` by `600` for the grid, `600` wide for the list |
| `columns` | Grid only: columns of icons | `5` |
| `cmd_logout`, `cmd_reboot`, `cmd_poweroff`, `cmd_suspend` | What the power screen runs | see below |
| `rows` | List only: results shown at once | `8` |
| `top` | List only: distance from the top of the screen, in percent | `25` |
| `font` | Path to a `.ttf` file **without** the extension, then `/` and the size | `/usr/share/fonts/TTF/Inter/Inter-Medium/11` |

If the font can't be loaded, DejaVu Sans, Liberation Sans, Noto Sans or another common font under `/usr/share/fonts` is used.

Real transparency needs a compositor. Without one, the window blends itself over the wallpaper.

## Power screen

`wlaunch --power`, or the logout button in the launcher, shows a dark, almost opaque screen with five large choices: Cancel, Logout, Reboot, Poweroff and Suspend. It replaces a small GTK program that did the same.

| Key or mouse | Action |
|---|---|
| Left, Right, Tab, Shift+Tab | Choose |
| L, R, P, S, C | Choose Logout, Reboot, Poweroff, Suspend or Cancel |
| Enter, Space, click on a choice | Do it |
| Escape, C, click on the empty screen | Cancel |

Cancel is chosen when it opens, so a stray Enter does nothing. The chosen one lights up in its own color. Each choice runs a shell command, set in `wlaunch.conf`; these are the defaults:

```
cmd_logout   = killall X & killall Xorg & killall Xorg.bin & killall labwc & killall sway & killall weston &
cmd_reboot   = wmreboot &
cmd_poweroff = wmpoweroff &
cmd_suspend  = pm-suspend &
```

Bind it to a key like the launcher, or give a panel launcher button the command `wlaunch --power`.

## Command line

```
wlaunch [--config FOLDER]
  --config FOLDER   settings and history folder (default ~/.config/wlaunch)
  --search WORDS    print what WORDS would find, without opening a window
  --power           the logout, reboot, poweroff and suspend screen
  --help, --version
```

## Known limitations

- The window is centered on the whole X screen. With several monitors side by side it sits in the middle of all of them.
- No animations and no search of anything but applications (no files, calculator or settings).
- Search matches ASCII letters; other letters match only as typed.
- It starts applications from their `Exec` line only. Desktop actions ("New window") are not offered.
- SVG icons depend on your Imlib2; no HiDPI scaling.

## Project layout

```
Makefile
data/          example settings
src/Main.cc    the window, keys and mouse
src/Apps.cc    reading .desktop files, starting applications, history
src/Match.cc   searching and ranking
src/Icons.cc   finding and loading icons
src/Power.cc   the power screen
src/Fonts.cc   loading the label font
src/Settings.cc  wlaunch.conf
src/Canvas.cc  pixels, text and putting them on screen
src/XUtil.cc   X11 helpers
```

## License

Released under the GNU GPL.
