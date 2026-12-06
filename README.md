# wlaunch

A small application launcher for X11, looking like the Windows 11 Start menu. A 700 by 720 window opens bottom-center, just above the panel: a search box on top, a grid of **Pinned** applications with an **All apps** button, a **Recommended** list of what you started last, and your name with a power button along the bottom. Type a few letters, press Enter. It also does sums, finds files and recent documents, and opens the power screen when you type `shutdown`.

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

`wlaunch` goes to `/usr/bin/`, an example settings file to `/usr/share/doc/wlaunch/wlaunch.conf.example` and an icon to `/usr/share/pixmaps/wlaunch.png`. `PREFIX`, `BINDIR`, `DOCDIR` and `DESTDIR` can be overridden. `make VERSION=1.0` sets what `--version` prints (run `make clean` first if it is already built). `sudo make uninstall` removes the installed files.

Bind it to a key in your window manager, for example in Openbox `rc.xml`:

```xml
<keybind key="A-space"><action name="Execute"><command>wlaunch</command></action></keybind>
```

Starting it while it is already open closes it, so the same key opens and closes it. A panel launcher button that runs `wlaunch` does the same.

## Using it

In every style:

| Key or mouse | Action |
|---|---|
| Typing | Search; several words must all match |
| Enter, click on a result | Start the chosen application and close (after Tab completion, see below) |
| Enter with nothing found | Run what you typed as a shell command |
| Up, Down | Move the choice |
| Ctrl+N or Ctrl+J, Ctrl+P or Ctrl+K | Move down or up |
| Backspace, Ctrl+U, Ctrl+W, Ctrl+Backspace | Delete a character, the search, or a word |
| Ctrl+C, click outside the window | Close |
| Escape | Close (in All apps with nothing typed: go back) |

Other keys and the mouse differ by style:

| Key or mouse | `start` | `grid` | `list` |
|---|---|---|---|
| Left, Right | Move the choice (pinned and recommended); no effect on search results or All apps | Move the choice | Move the text cursor |
| Home, End | First or last entry | First or last result | Start or end of the text (also Ctrl+A, Ctrl+E) |
| Page Up, Page Down | Move by 8 in search results and All apps | Move by a screenful | Move by a screenful |
| Tab, Shift+Tab | Complete a program name from your `PATH` | Same | Move down or up |
| Delete | | | Delete the character after the cursor |
| Mouse wheel | Scroll search results and All apps by 3 rows | Scroll by a row | Scroll by a row |
| Resting the pointer | Tooltip with the application's comment | Same | |
| Click on the x in the search box | Clear the search | Same | |
| Click on the power or logout button | Open the power screen | Same | |
| Right click on an application | Menu: Open, Pin to Start or Unpin from Start | | |
| Drag a pinned application | Move it to another place among the pinned ones | | |
| Click on All apps / Back | Show the alphabetical list, or return | | |

Tab completion works on everything typed so far; each further press gives the next program that starts with it. If an application does nothing but start that program, it is chosen, so that `Terminal=true` and the like apply. Otherwise no result is highlighted and Enter runs the completed command; Down goes to the results.

### The scroll bar

In every style it looks and behaves like the one in Windows 11: a thin line at rest, which widens when the pointer is on it to show a track and two arrows. Drag the thumb, click an arrow to move by a row, or click the track above or below the thumb to move by a page; holding the button repeats. The mouse wheel works too.

### Pinning

Right click on any application in the Start style, in the pinned apps, the recommended ones, the search results or All apps, and choose **Pin to Start** or **Unpin from Start**. Drag a pinned application onto another place to move it; a click without moving still starts it, when the button is let go, and Escape lets go of a drag. At most 18 can be pinned.

The list is kept in `~/.config/wlaunch/pinned` (desktop ids, one per line). Once that file exists it decides which applications are pinned, instead of the `pinned` setting or the ones used most. Delete it to go back to those.

### Sums, power words and files

- **Sums:** type `2+3*4`, `(10-4)/3` or `2^10`, and the result is shown in place of the applications. Enter copies it to the clipboard. The operators are `+ - * / % ^` (`%` is the remainder), brackets work, and a comma may stand for the decimal point. With a leading `=` the functions `sqrt sin cos tan asin acos atan log ln exp abs floor ceil round` and the constants `pi` and `e` can be used too, as in `=sqrt(2)*pi`. Text with letters in it is a search as usual.
- **Power words:** typing the start of `shutdown`, `poweroff`, `reboot`, `restart`, `logout`, `sleep`, `suspend` or `power` (at least three letters) offers an entry for it. Enter opens the power screen with that choice made, so one more Enter does it; Escape cancels.
- **Files:** with two letters or more, files and folders whose names contain all the words are listed under **Documents**, after the applications. Recently used documents (the same list as under Recommended) come first, then files found in Documents, Downloads, Desktop, Pictures, Music and Videos, to five folders deep (the folders of `file_dirs` if you set it). Enter opens one with `xdg-open`. The folders are read when you first type, and not again until the next start. Set `files = off` to switch this off.

### The Start style

With nothing typed: up to three rows of six **pinned** applications (set them with `pinned`; by default the ones you use most, then alphabetical order; names that match no application are skipped), then **Recommended**: up to six places for the applications you started last (kept in `~/.config/wlaunch/recent`) and the documents you used last (from `~/.local/share/recently-used.xbel`; at least half the places are for applications, the rest for documents; `files = off` hides the documents). A low window shows fewer rows of both. Click a document, or choose it and press Enter, to open it with `xdg-open`. Typing shows a **Best match** and the other matching **Apps**. **All apps** lists everything alphabetically with letter headings. A scroll bar appears at the right when a list is longer than the window. The window sits above the panel, using the work area the panel reserves.

In `style = grid`: the grid has five columns of 48 pixel icons with the name below, two lines at most, and a scroll bar when there are more rows than fit. The first result is chosen when you start, so Enter alone starts the first application; with nothing typed, the applications you have started come first, most used at the top, and the rest follow alphabetically. The pointer chooses what it moves over.

### Search

Letters can be spread out and still match: `ffx` finds Firefox, `vsc` finds Visual Studio Code. The first letter must start a word, so `fire` does not find LibreOffice. Matches in the name rank first, then the command, the generic name ("Web Browser"), keywords and the comment. Applications you start often move up. In the grid and list styles, with nothing typed, they come first. The counts are in `~/.config/wlaunch/history`.

### Which applications are listed

Every `.desktop` file in `$XDG_DATA_HOME/applications` (default `~/.local/share/applications`) and in each of `$XDG_DATA_DIRS` (default `/usr/local/share:/usr/share`), in subfolders too. A file in an earlier folder replaces one with the same name in a later folder, so you can override a system entry in your own folder. There are no categories.

These are left out:

- `NoDisplay=true` and `Hidden=true` entries
- entries that are not applications (links, directories)
- entries whose `TryExec` program is not installed
- entries with `OnlyShowIn` that doesn't list your desktop, or `NotShowIn` that does (the desktop is read from `XDG_CURRENT_DESKTOP`; if it is not set, `OnlyShowIn` entries are hidden)

Names, comments and keywords come in your language when the file has them. Applications with `Terminal=true` start in `$TERMINAL`, else `x-terminal-emulator`, else `xterm`. The codes for files and URLs in `Exec` (`%f`, `%U` and the like) are dropped.

### Icons

An icon given as a path is used as it is. A name is looked up in the `hicolor` theme and then in the other themes in `$XDG_DATA_HOME/icons` (default `~/.local/share/icons`), `~/.icons`, the `icons` folder of each of `$XDG_DATA_DIRS`, `/usr/local/share/icons` and `/usr/share/icons`, and then in `/usr/share/pixmaps`, as PNG or XPM, in the size that fits best. Drawn (SVG) icons are tried last and work only if your Imlib2 can read them. Without an icon, a grey rounded square is drawn. 

## Settings

Optional. Copy `wlaunch.conf.example` to `~/.config/wlaunch/wlaunch.conf` (or `$XDG_CONFIG_HOME/wlaunch/`). One `key = value` per line. `#` at the start of a line or after a space starts a comment. Mistakes are reported on the terminal and skipped.

| Key | Meaning | Default |
|---|---|---|
| `style` | `start` (Windows 11), `grid` (as dlauncher) or `list` (one column) | `start` |
| `pinned` | Start: up to 18 pinned apps, comma separated desktop ids or names, e.g. `firefox, Terminal, htop`; ignored once you pin or move one yourself (see Pinning) | most used |
| `files` | `on` or `off`: also search files and recent documents | `on` |
| `file_dirs` | Comma separated folders to search for files, e.g. `~/Documents, ~/Projects` | the user folders |
| `margin` | Start: space between the window and the panel, in pixels (0 to 500) | `12` |
| `icon_size` | Icon size (16 to 256; at most 48 is used in `start`) | `48` for the grid, `32` otherwise |
| `background` | Color and opacity, `0xAARRGGBB`, or `0xRRGGBB` for opaque. Also used by the power screen | `0xf2202024` (start), `0xf0202020` |
| `width`, `height` | Window size in pixels (300 to 4000, 200 to 3000; `start` is at least 320 high) | `700` by `720` for start, `750` by `600` for the grid, `600` wide for the list |
| `columns` | Grid only: columns of icons (1 to 12) | `5` |
| `cmd_logout`, `cmd_reboot`, `cmd_poweroff`, `cmd_suspend` | What the power screen runs | see below |
| `rows` | List only: results shown at once (1 to 30) | `8` |
| `top` | List only: distance from the top of the screen, in percent (0 to 90) | `25` |
| `font` | Path to a `.ttf` file **without** the extension, then `/` and the size | `/usr/share/fonts/TTF/Inter/Inter-Medium/11` |

If the font can't be loaded, DejaVu Sans, Liberation Sans, Noto Sans or another common font under `/usr/share/fonts` is used.

Real transparency needs a compositor. Without one, the window blends itself over the wallpaper.

## Power screen

`wlaunch --power`, or the logout button in the launcher, shows a dark, almost opaque screen with five large choices: Cancel, Logout, Reboot, Poweroff and Suspend. It replaces a small GTK program that did the same.

| Key or mouse | Action |
|---|---|
| Left or Up, Right or Down, Tab, Shift+Tab | Move the choice |
| Home, End | Choose the first or last |
| L, R, P, S | Choose Logout, Reboot, Poweroff or Suspend (Enter then does it) |
| Enter, Space | Do the chosen one |
| Click on a choice | Do it |
| Escape, C, click on the empty screen | Cancel |

Cancel is chosen when it opens, so a stray Enter does nothing. The chosen one lights up in its own color. The `icon_size` setting applies here too (default 64). Each choice runs a shell command, set in `wlaunch.conf`; these are the defaults:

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
  --config FOLDER   settings and history folder (default $XDG_CONFIG_HOME/wlaunch,
                    else ~/.config/wlaunch); --config=FOLDER works too
  --search WORDS    print the first 30 matches (name and id), without opening a window
  --power           the logout, reboot, poweroff and suspend screen (also --session)
  --help, -h
  --version, -v
```

## Known limitations

- The window is centered on the whole X screen. With several monitors side by side it sits in the middle of all of them.
- No animations and no search of settings, the web or file contents. Files are found by name only, from a list of up to 40,000 read in a quarter of a second at most; a very large folder may be left incomplete.
- Search matches ASCII letters; other letters match only as typed.
- It starts applications from their `Exec` line only. Desktop actions ("New window") are not offered.
- SVG icons depend on your Imlib2; no HiDPI scaling.

## Project layout

```
Makefile
data/wlaunch.conf    example settings
data/wlaunch.png     icon
src/Main.cc          the window, keys and mouse
src/Apps.cc          reading .desktop files, starting applications, history
src/Match.cc         searching and ranking
src/Icons.cc         finding and loading icons
src/Power.cc         the power screen
src/Fonts.cc         loading the label font
src/Settings.cc      wlaunch.conf
src/Options.h        the settings and their defaults
src/Canvas.cc        pixels, text and putting them on screen
src/Calc.cc          sums in the search box
src/Files.cc         finding files and recent documents
src/Scrollbar.cc     the scroll bar
src/XUtil.cc         X11 helpers
```

## License

Released under the GNU GPL.
