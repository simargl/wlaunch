#include <fcntl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>
#include <string.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include "XUtil.h"

Atom atom(Display *dpy, const char *name)
{
    return XInternAtom(dpy, name, False);
}

std::vector<long> property(Display *dpy, Window w, const char *name, long max)
{
    Atom type;
    int format = 0;
    unsigned long n = 0, rest;
    unsigned char *data = NULL;
    std::vector<long> values;

    if (XGetWindowProperty(dpy, w, atom(dpy, name), 0, max, False, AnyPropertyType,
            &type, &format, &n, &rest, &data) == Success && data)
    {
        if (format == 32)
            values.assign((long *)data, (long *)data + n);
        XFree(data);
    }
    return values;
}

void sendMessage(Display *dpy, Window target, long mask, Window w, Atom type,
        long a, long b, long c, long d)
{
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = type;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = a;
    ev.xclient.data.l[1] = b;
    ev.xclient.data.l[2] = c;
    ev.xclient.data.l[3] = d;
    XSendEvent(dpy, target, False, mask, &ev);
}

long long nowMs()
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static int quietError(Display *, XErrorEvent *) { return 0; }

void copyToClipboard(const std::string &text)
{
    if (fork() != 0) return;

    /* the child: its own connection, no terminal, and the selection until it is lost */
    setsid();
    for (int fd = 0; fd < 64; fd++) close(fd);
    int null = open("/dev/null", O_RDWR);
    if (null >= 0)
    {
        dup2(null, 0);
        dup2(null, 1);
        dup2(null, 2);
        if (null > 2) close(null);
    }
    XSetErrorHandler(quietError);
    Display *d = XOpenDisplay(NULL);
    if (!d) _exit(1);

    Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
    Atom owned[2] = { atom(d, "CLIPBOARD"), XA_PRIMARY };
    Atom utf8 = atom(d, "UTF8_STRING"), targets = atom(d, "TARGETS"), plain = atom(d, "TEXT");
    int held = 0;
    for (int i = 0; i < 2; i++)
    {
        XSetSelectionOwner(d, owned[i], w, CurrentTime);
        if (XGetSelectionOwner(d, owned[i]) == w) held |= 1 << i;
    }

    long long until = nowMs() + 3600000LL; /* never stays for ever */
    while (held && nowMs() < until)
    {
        if (!XPending(d))
        {
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(ConnectionNumber(d), &fds);
            struct timeval tv = { 1, 0 };
            select(ConnectionNumber(d) + 1, &fds, NULL, NULL, &tv);
            continue;
        }
        XEvent ev;
        XNextEvent(d, &ev);
        if (ev.type == SelectionClear)
        {
            for (int i = 0; i < 2; i++)
                if (ev.xselectionclear.selection == owned[i]) held &= ~(1 << i);
        }
        else if (ev.type == SelectionRequest)
        {
            XSelectionRequestEvent &rq = ev.xselectionrequest;
            XSelectionEvent reply;
            memset(&reply, 0, sizeof(reply));
            reply.type = SelectionNotify;
            reply.display = rq.display;
            reply.requestor = rq.requestor;
            reply.selection = rq.selection;
            reply.target = rq.target;
            reply.time = rq.time;
            Atom prop = rq.property ? rq.property : rq.target;
            reply.property = prop;
            if (rq.target == targets)
            {
                Atom list[4] = { targets, utf8, XA_STRING, plain };
                XChangeProperty(d, rq.requestor, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)list, 4);
            }
            else if (rq.target == utf8 || rq.target == XA_STRING || rq.target == plain)
                XChangeProperty(d, rq.requestor, prop, rq.target == XA_STRING ? XA_STRING : utf8, 8,
                        PropModeReplace, (const unsigned char *)text.data(), (int)text.size());
            else
                reply.property = None;
            XSendEvent(d, rq.requestor, False, 0, (XEvent *)&reply);
            XFlush(d);
        }
    }
    _exit(0);
}
