/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Companion link: see companion_link.h. The state machine and the text format are pure and tested on Linux; the Windows glue at the
 * end is the only part that touches a window, and only the Companion's own window (FindWindowW, once per message). */
#include "companion_link.h"

#if EARBEAR_COMPANION_LINK

#include <stdio.h>
#include <string.h>

static const char *const PHASE_TXT[4] = {"focus", "short", "long", "idle"};
static const char *const MEDIA_TXT[3] = {"play", "pause", "stopped"};

void eb_clink_init(eb_clink *c, eb_clink_send_fn send, void *user)
{
    memset(c, 0, sizeof *c);
    c->send = send;
    c->user = user;
    c->t_send = -1e9;
}

/* ---------------------------------------------------------------- names */
void eb_clink_clean_name(const char *in, char *out)
{
    size_t n = 0, len = in ? strlen(in) : 0, i;
    char tmp[EB_CLINK_NAME_MAX + 1];
    n = len > EB_CLINK_NAME_MAX ? EB_CLINK_NAME_MAX : len;
    if (len > EB_CLINK_NAME_MAX)                                   /* do not cut a UTF-8 sequence in half */
        while (n > 0 && ((unsigned char)in[n] & 0xC0) == 0x80)
            n--;
    for (i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)in[i];
        tmp[i] = (ch < 0x20 || ch == 0x7F || ch == ';') ? ' ' : (char)ch;
    }
    while (n > 0 && tmp[n - 1] == ' ')
        n--;
    memcpy(out, tmp, n);
    out[n] = 0;
}

void eb_clink_preset_name(const eb_pomo *p, int slot, char *out)
{
    char t[40], full[64];
    eb_pomo_preset_text(&p->presets[slot < 0 || slot > 1 ? 0 : slot], t, sizeof t);
    snprintf(full, sizeof full, "%d: %s", (slot < 0 || slot > 1 ? 0 : slot) + 1, t);
    eb_clink_clean_name(full, out);
}

/* ---------------------------------------------------------------- state text */
void eb_clink_snapshot(const eb_pomo *p, eb_clink_snap *s)
{
    const eb_cycle *cy = &p->cy;
    int active = eb_pomo_active(p), started, i, cur = -1;
    int64_t total, rem;
    memset(s, 0, sizeof *s);
    started = active && (cy->running || cy->index > 0 || eb_cycle_elapsed_ms(cy) > 0);        /* any elapsed time counts: permille would hide the first second */
    total = eb_cycle_duration_ms(cy) / 1000;
    rem = (cy->remaining_ms + 999) / 1000;
    s->total_s = total < 0 ? 0 : (total > 86400 ? 86400 : (int)total);
    s->remaining_s = active ? (rem < 0 ? 0 : (rem > 86400 ? 86400 : (int)rem)) : s->total_s;
    s->running = active && cy->running ? 1 : 0;
    s->phase = started ? (int)eb_cycle_cur_phase(cy) : 3;
    s->media = s->running ? 0 : (started ? 1 : 2);
    s->session = eb_cycle_session_number(cy);
    s->sessions = cy->cfg.sessions;
    s->npresets = 2;
    for (i = 0; i < 2; i++) {
        eb_clink_preset_name(p, i, s->presets[i]);
        if (cur < 0 && eb_cycle_cfg_equal(&cy->cfg, &p->presets[i]))
            cur = i;
    }
    snprintf(s->preset, sizeof s->preset, "%s", cur >= 0 ? s->presets[cur] : "custom");
}

int eb_clink_same(const eb_clink_snap *a, const eb_clink_snap *b)
{
    int i;
    if (a->phase != b->phase || a->running != b->running || a->total_s != b->total_s || a->session != b->session || a->sessions != b->sessions ||
        a->media != b->media || a->npresets != b->npresets || strcmp(a->preset, b->preset))
        return 0;
    if (!a->running && a->remaining_s != b->remaining_s)           /* while it runs the time moves by itself: that is not a change */
        return 0;
    for (i = 0; i < a->npresets && i < EB_CLINK_MAX_PRESETS; i++)
        if (strcmp(a->presets[i], b->presets[i]))
            return 0;
    return 1;
}

size_t eb_clink_build(const eb_clink_snap *s, unsigned long long from, char *out, size_t cap)
{
    char names[EB_CLINK_MAX_PRESETS * (EB_CLINK_NAME_MAX + 1) + 1], cur[EB_CLINK_NAME_MAX + 1], one[EB_CLINK_NAME_MAX + 1];
    size_t pos = 0;
    int i, n, ph = s->phase, md = s->media;
    if (!out || cap == 0)
        return 0;
    names[0] = 0;
    n = s->npresets < 0 ? 0 : (s->npresets > EB_CLINK_MAX_PRESETS ? EB_CLINK_MAX_PRESETS : s->npresets);
    for (i = 0; i < n; i++) {
        eb_clink_clean_name(s->presets[i], one);
        if (i) strcat(names, ";");
        strcat(names, one);
    }
    eb_clink_clean_name(s->preset, cur);
    ph = ph < 0 || ph > 3 ? 3 : ph;
    md = md < 0 || md > 2 ? 2 : md;
    {
        int w = snprintf(out, cap, "v=1\nfrom=%llu\nphase=%s\nrunning=%d\ntotal_s=%d\nremaining_s=%d\ncycle=%d/%d\npreset=%s\npresets=%s\nmedia=%s\n",
                         from, PHASE_TXT[ph], s->running ? 1 : 0, s->total_s < 0 ? 0 : s->total_s, s->remaining_s < 0 ? 0 : s->remaining_s,
                         s->session, s->sessions, cur, names, MEDIA_TXT[md]);
        if (w < 0 || (size_t)w >= cap || (size_t)w > EB_CLINK_MAX_TEXT)
            return 0;
        pos = (size_t)w;
    }
    return pos;
}

/* ---------------------------------------------------------------- commands */
static int cmd_id(const char *v)
{
    static const char *const names[] = {"start", "pause", "resume", "skip", "stop", "preset"};
    int i;
    for (i = 0; i < 6; i++)
        if (!strcmp(v, names[i]))
            return i + 1;
    return 0;
}

static int parse_cmd(const void *data, size_t len, eb_clink_cmd *out)
{
    char buf[EB_CLINK_MAX_CMD + 1], *line, *nl;
    int have_cmd = 0, have_name = 0;
    size_t i;
    memset(out, 0, sizeof *out);
    if (!data || len == 0 || len > EB_CLINK_MAX_CMD)
        return 0;
    memcpy(buf, data, len);
    if (buf[len - 1] == 0)                                          /* a sender may count the terminating NUL: exactly one is fine */
        len--;
    buf[len] = 0;
    if (len == 0)
        return 0;
    for (i = 0; i < len; i++) {                                     /* only printable bytes and \n; no NUL, no \r, no tabs */
        unsigned char ch = (unsigned char)buf[i];
        if (ch == '\n')
            continue;
        if (ch < 0x20 || ch == 0x7F)
            return 0;
    }
    line = buf;
    while (*line) {
        char *eq, *key, *val;
        nl = strchr(line, '\n');
        if (nl) *nl = 0;
        if (*line == 0)                                             /* an empty line is garbage */
            return 0;
        eq = strchr(line, '=');
        if (!eq || eq == line || eq[1] == 0)
            return 0;
        *eq = 0;
        key = line;
        val = eq + 1;
        if (!strcmp(key, "cmd")) {
            if (have_cmd || !(out->cmd = cmd_id(val)))
                return 0;
            have_cmd = 1;
        } else if (!strcmp(key, "name")) {
            if (have_name || strlen(val) > EB_CLINK_NAME_MAX || strchr(val, ';'))
                return 0;
            memcpy(out->name, val, strlen(val) + 1);
            have_name = 1;
        } else {
            return 0;                                               /* unknown key: the whole message is ignored */
        }
        if (!nl)
            break;
        line = nl + 1;                                              /* a single closing \n leaves an empty tail, which ends the loop */
    }
    if (!have_cmd || (out->cmd == EB_CLC_PRESET) != have_name) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    return 1;
}

int eb_clink_parse_cmd(const void *data, size_t len, eb_clink_cmd *out)
{
    if (parse_cmd(data, len, out))
        return 1;
    memset(out, 0, sizeof *out);                                    /* a refused message leaves nothing behind */
    return 0;
}

int eb_clink_apply(eb_pomo *p, const eb_clink_cmd *c)
{
    int slot;
    char nm[EB_CLINK_NAME_MAX + 1];
    if (!eb_pomo_active(p))                                        /* the tick box is the user's own switch: never turned on from outside */
        return 0;
    switch (c->cmd) {
    case EB_CLC_START:
    case EB_CLC_RESUME: eb_cycle_start(&p->cy); return 1;
    case EB_CLC_PAUSE: eb_cycle_pause(&p->cy); return 1;
    case EB_CLC_SKIP: eb_pomo_skip(p); return 1;
    case EB_CLC_STOP: eb_pomo_reset(p); return 1;
    case EB_CLC_PRESET:
        for (slot = 0; slot < 2; slot++) {
            eb_clink_preset_name(p, slot, nm);
            if (!strcmp(nm, c->name)) {
                eb_pomo_load_preset(p, slot);
                return 1;
            }
        }
        return 0;
    default: return 0;
    }
}

/* ---------------------------------------------------------------- state machine */
int eb_clink_tick(eb_clink *c, int enabled, const eb_pomo *p, unsigned long long from, double now)
{
    eb_clink_snap s;
    char text[EB_CLINK_MAX_TEXT + 1];
    size_t n;
    if (!enabled || !c->send || !(now >= 0.0)) {                   /* off: nothing is looked at, nothing is sent */
        c->called = 0;
        return 0;
    }
    if (!c->called || now < c->t_call || now - c->t_call > 1.0)    /* it was off (or the program stalled): the next state goes out at once */
        c->have = 0;
    c->called = 1;
    c->t_call = now;
    if (now < c->t_send)                                           /* clock went back: do not wait for it */
        c->t_send = now - EB_CLINK_MIN_GAP_S;
    if (now - c->t_send < EB_CLINK_MIN_GAP_S)                      /* never faster than this, whatever changed */
        return 0;
    eb_clink_snapshot(p, &s);
    if (c->have && eb_clink_same(&s, &c->last) && !(s.running && now - c->t_send >= EB_CLINK_RESYNC_S))
        return 0;
    n = eb_clink_build(&s, from, text, sizeof text);
    if (!n)
        return 0;
    c->last = s;                                                   /* an attempt counts as sent: no retry loop if nobody listens */
    c->have = 1;
    c->t_send = now;
    c->send(c->user, text, n);
    return 1;
}

int eb_clink_command(eb_clink *c, int enabled, unsigned long long magic, const void *data, size_t len, eb_pomo *p, double now)
{
    eb_clink_cmd cmd;
    if (!enabled || magic != EB_CLINK_MAGIC_CMD || len > EB_CLINK_MAX_CMD || !(now >= 0.0))
        return 0;
    if (c->cmd_n == EB_CLINK_CMD_PER_S) {                          /* the oldest of the last five is more than a second old, or this one is dropped */
        double oldest = c->cmd_t[c->cmd_pos];
        if (now < oldest) { c->cmd_n = 0; c->cmd_pos = 0; }
        else if (now - oldest < 1.0) return 0;
    }
    c->cmd_t[c->cmd_pos] = now;                                    /* every message that gets this far counts, valid or not */
    c->cmd_pos = (c->cmd_pos + 1) % EB_CLINK_CMD_PER_S;
    if (c->cmd_n < EB_CLINK_CMD_PER_S)
        c->cmd_n++;
    if (!eb_clink_parse_cmd(data, len, &cmd))
        return 0;
    return eb_clink_apply(p, &cmd);
}

/* ---------------------------------------------------------------- Windows glue */
#ifdef _WIN32

static eb_clink g_clink;

/* The only two calls that reach another program's window. FindWindowW looks for the Companion's class once per message; if it
 * is not there nothing else happens. SendMessageTimeoutW cannot hang EarBear: 200 ms at most, and at once if the target is hung. */
static void win_send(void *user, const char *text, size_t len)
{
    HWND dst = FindWindowW(L"CompanionPetWindow", NULL);
    COPYDATASTRUCT cds;
    DWORD_PTR res = 0;
    if (!dst)
        return;
    cds.dwData = EB_CLINK_MAGIC_STATE;
    cds.cbData = (DWORD)len;
    cds.lpData = (PVOID)text;
    (void)SendMessageTimeoutW(dst, WM_COPYDATA, (WPARAM)(HWND)user, (LPARAM)&cds, SMTO_ABORTIFHUNG, 200, &res);
}

void eb_clink_win_tick(HWND h, const eb_prefs *pr, double now)
{
    if (!g_clink.send)
        eb_clink_init(&g_clink, win_send, h);
    g_clink.user = (void *)h;
    (void)eb_clink_tick(&g_clink, pr->companion_link, &pr->pomo, (unsigned long long)(ULONG_PTR)h, now);
}

LRESULT eb_clink_win_copydata(LPARAM l, eb_prefs *pr, double now, int *dirty)
{
    const COPYDATASTRUCT *cds = (const COPYDATASTRUCT *)l;
    if (!pr->companion_link || !cds || cds->cbData > EB_CLINK_MAX_CMD || (cds->cbData && !cds->lpData))
        return FALSE;
    if (!eb_clink_command(&g_clink, 1, (unsigned long long)cds->dwData, cds->lpData, cds->cbData, &pr->pomo, now))
        return FALSE;
    *dirty = 1;
    return TRUE;
}

#endif
#endif
