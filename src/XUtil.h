#ifndef _XUTIL_H_
#define _XUTIL_H_

#include <string>
#include <vector>
#include <X11/Xlib.h>

/* Xlib remembers atoms it has seen, so this costs one round trip per name */
Atom atom(Display *dpy, const char *name);

/* a property of 32 bit items; empty if it is missing */
std::vector<long> property(Display *dpy, Window w, const char *name, long max = 1024);

/* a ClientMessage about w, sent to target */
void sendMessage(Display *dpy, Window target, long mask, Window w, Atom type,
        long a = 0, long b = 0, long c = 0, long d = 0);

/* Put text on the clipboard. A small background process holds it until
 * something else is copied, as X requires. */
void copyToClipboard(const std::string &text);

/* milliseconds, from any fixed start */
long long nowMs();

#endif
