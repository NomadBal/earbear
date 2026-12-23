/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Companion link (optional, off by default): tells a small desktop pet program, the "Companion", what the timer is doing and
 * accepts a few simple commands back. It uses ordinary window messages only: WM_COPYDATA, sent to the Companion's top-level window
 * (class "CompanionPetWindow", found with FindWindowW at send time) and received on EarBear's own main window.
 * No hooks, no process or window enumeration, no OpenProcess, no shared memory, pipes, sockets or files.
 * The protocol is described in docs/COMPANION_LINK.md.
 *
 * Build switch: -DEARBEAR_COMPANION_LINK=0 leaves the whole feature out (this file's code, the call-site macros, the Settings row). */
#ifndef EB_COMPANION_LINK_H
#define EB_COMPANION_LINK_H

#include "eb.h"

#if EARBEAR_COMPANION_LINK

#include <stddef.h>
#include "pomo.h"
#include "settings.h"

#define EB_CLINK_MAGIC_STATE 0x434F4D50ul   /* "COMP": EarBear -> Companion */
#define EB_CLINK_MAGIC_CMD   0x434F4D43ul   /* "COMC": Companion -> EarBear */
#define EB_CLINK_MAX_TEXT    1024           /* bytes of a state message */
#define EB_CLINK_MAX_CMD     256            /* bytes of a command we accept */
#define EB_CLINK_MAX_PRESETS 8
#define EB_CLINK_NAME_MAX    24             /* bytes of a preset name */
#define EB_CLINK_RESYNC_S    30.0           /* one re-sync message while the timer runs */
#define EB_CLINK_MIN_GAP_S   0.5            /* never two messages closer than this */
#define EB_CLINK_CMD_PER_S   5              /* commands handled per second at most */

/* What the timer looks like, reduced to what the message says. */
typedef struct {
    int phase;                  /* 0 focus, 1 short, 2 long, 3 idle */
    int running;
    int total_s, remaining_s;
    int session, sessions;      /* cycle=session/sessions */
    int media;                  /* 0 play, 1 pause, 2 stopped */
    char preset[EB_CLINK_NAME_MAX + 1];
    int npresets;
    char presets[EB_CLINK_MAX_PRESETS][EB_CLINK_NAME_MAX + 1];
} eb_clink_snap;

typedef enum { EB_CLC_NONE = 0, EB_CLC_START, EB_CLC_PAUSE, EB_CLC_RESUME, EB_CLC_SKIP, EB_CLC_STOP, EB_CLC_PRESET } eb_clink_cmdid;

typedef struct {
    int cmd;                    /* eb_clink_cmdid */
    char name[EB_CLINK_NAME_MAX + 1];
} eb_clink_cmd;

/* Where a message goes. The Windows glue sets it to FindWindowW + SendMessageTimeoutW; the tests set a recorder. */
typedef void (*eb_clink_send_fn)(void *user, const char *text, size_t len);

typedef struct {
    eb_clink_send_fn send;
    void *user;
    int called;                 /* tick was called before */
    double t_call;              /* time of the last tick call */
    int have;                   /* a state was sent (or attempted) and last holds it */
    eb_clink_snap last;
    double t_send;
    double cmd_t[EB_CLINK_CMD_PER_S];   /* times of the last handled commands (ring) */
    int cmd_n, cmd_pos;
} eb_clink;

void eb_clink_init(eb_clink *c, eb_clink_send_fn send, void *user);

/* ---- pure functions (no Windows, tested natively) ---- */
void eb_clink_clean_name(const char *in, char *out);                       /* out: EB_CLINK_NAME_MAX + 1 bytes; no ';', no control bytes, no cut UTF-8 */
void eb_clink_preset_name(const eb_pomo *p, int slot, char *out);          /* "1: 25 / 5 / 15 x 4" */
void eb_clink_snapshot(const eb_pomo *p, eb_clink_snap *s);
int eb_clink_same(const eb_clink_snap *a, const eb_clink_snap *b);        /* same state; remaining time only counts while stopped */
size_t eb_clink_build(const eb_clink_snap *s, unsigned long long from, char *out, size_t cap);   /* text length, 0 if it does not fit */
int eb_clink_parse_cmd(const void *data, size_t len, eb_clink_cmd *out);   /* 1 = valid, strict */
int eb_clink_apply(eb_pomo *p, const eb_clink_cmd *c);                     /* 1 = done; the preset name must match exactly */

/* ---- state machine (pure; time and sending are passed in) ---- */
int eb_clink_tick(eb_clink *c, int enabled, const eb_pomo *p, unsigned long long from, double now);     /* 1 = a message was sent */
int eb_clink_command(eb_clink *c, int enabled, unsigned long long magic, const void *data, size_t len, eb_pomo *p, double now);   /* 1 = applied */

#ifdef _WIN32
#include <windows.h>
void eb_clink_win_tick(HWND h, const eb_prefs *pr, double now);
LRESULT eb_clink_win_copydata(LPARAM l, eb_prefs *pr, double now, int *dirty);
#endif

/* The call sites in main.c. With the switch off at run time the cost is one integer test. */
#define EB_CLINK_TICK(hwnd, prefs, now) do { if ((prefs)->companion_link) eb_clink_win_tick((hwnd), (prefs), (now)); } while (0)
#define EB_CLINK_CASE_COPYDATA(l, prefs, now, dirty) case WM_COPYDATA: return eb_clink_win_copydata((l), (prefs), (now), (dirty));

#else   /* feature compiled out: nothing is left */

#define EB_CLINK_TICK(hwnd, prefs, now) ((void)0)
#define EB_CLINK_CASE_COPYDATA(l, prefs, now, dirty)

#endif
#endif
