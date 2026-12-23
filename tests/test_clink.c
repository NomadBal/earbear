/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests of src/companion_link.c (pure part): the text of the state message and its round trip, the strict command parser, the
 * limits, the send rules (only on changes, one re-sync per 30 s, never faster than 0.5 s, nothing when off) and the command
 * rate limit. The Windows glue (FindWindowW, SendMessageTimeoutW) is not part of this test: it is a dozen lines, checked in the import list. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/companion_link.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- a recorder instead of the window ---- */
static struct { int n; char last[EB_CLINK_MAX_TEXT + 1]; size_t last_len; size_t max_len; } rec;
static void rec_send(void *u, const char *t, size_t n)
{
    (void)u;
    rec.n++;
    rec.last_len = n;
    if (n > rec.max_len) rec.max_len = n;
    memcpy(rec.last, t, n);
    rec.last[n] = 0;
}

/* ---- a reader for our own message: every line key=value, in this order ---- */
typedef struct { char v[8], from[32], phase[8], running[4], total[16], remaining[16], cycle[16], preset[64], presets[256], media[16]; int lines; } msg;
static int read_msg(const char *t, msg *m)
{
    static const char *const keys[10] = {"v", "from", "phase", "running", "total_s", "remaining_s", "cycle", "preset", "presets", "media"};
    char *dst[10] = {m->v, m->from, m->phase, m->running, m->total, m->remaining, m->cycle, m->preset, m->presets, m->media};
    size_t cap[10] = {8, 32, 8, 4, 16, 16, 16, 64, 256, 16};
    int i;
    memset(m, 0, sizeof *m);
    for (i = 0; i < 10; i++) {
        size_t kl = strlen(keys[i]), vl;
        const char *nl;
        if (strncmp(t, keys[i], kl) || t[kl] != '=') return 0;
        t += kl + 1;
        nl = strchr(t, '\n');
        if (!nl) return 0;
        vl = (size_t)(nl - t);
        if (vl >= cap[i]) return 0;
        memcpy(dst[i], t, vl);
        dst[i][vl] = 0;
        t = nl + 1;
        m->lines++;
    }
    return *t == 0;
}

static void run(eb_pomo *p, double secs)       /* the timer for so many seconds, in 60 ms steps like the program */
{
    double done = 0;
    while (done < secs) { eb_phase d; (void)eb_pomo_tick(p, 0.06, &d); done += 0.06; }
}

static int parse(const char *s, eb_clink_cmd *c) { return eb_clink_parse_cmd(s, strlen(s), c); }

static void test_names(void)
{
    char o[64], big[100];
    eb_pomo p;
    eb_clink_clean_name("Focus;Deep\nwork\r", o);
    CHECK(!strcmp(o, "Focus Deep work"), "';' and newlines become spaces: '%s'", o);
    eb_clink_clean_name("0123456789012345678901234567890", o);
    CHECK(strlen(o) == 24, "cut to 24 bytes: %zu", strlen(o));
    eb_clink_clean_name("0123456789012345678901\xC3\xA9\xC3\xA9", o);      /* the e-acute pair would end at byte 26: the second is cut whole */
    CHECK(strlen(o) == 24 && (unsigned char)o[22] == 0xC3 && (unsigned char)o[23] == 0xA9, "no half UTF-8 sequence: len %zu", strlen(o));
    eb_clink_clean_name("0123456789012345678901234\xC3\xA9", o);
    CHECK(strlen(o) == 24, "cut before a sequence start: %zu", strlen(o));
    eb_clink_clean_name("   ", o);
    CHECK(o[0] == 0, "only spaces gives an empty name");
    eb_clink_clean_name(NULL, o);
    CHECK(o[0] == 0, "NULL gives an empty name");
    memset(big, 'x', sizeof big - 1); big[sizeof big - 1] = 0;
    eb_clink_clean_name(big, o);
    CHECK(strlen(o) == 24, "long name");
    eb_pomo_init(&p);
    eb_clink_preset_name(&p, 0, o);
    CHECK(!strcmp(o, "1: 25 / 5 / 15 x 4"), "preset 1 name '%s'", o);
    eb_clink_preset_name(&p, 1, o);
    CHECK(!strcmp(o, "2: 50 / 10 / 30 x 3"), "preset 2 name '%s'", o);
    p.presets[1].focus_min = 180; p.presets[1].short_min = 60; p.presets[1].long_min = 120; p.presets[1].sessions = 12;
    eb_clink_preset_name(&p, 1, o);
    CHECK(strlen(o) <= EB_CLINK_NAME_MAX, "the longest preset name fits: '%s'", o);
}

static void test_snapshot_and_text(void)
{
    eb_pomo p;
    eb_clink_snap s, s2;
    char t[EB_CLINK_MAX_TEXT + 1];
    msg m;
    size_t n;
    eb_phase d;
    eb_pomo_init(&p);
    eb_clink_snapshot(&p, &s);
    CHECK(s.phase == 3 && !s.running && s.media == 2 && s.total_s == 1500 && s.remaining_s == 1500, "fresh timer is idle/stopped");
    CHECK(!strcmp(s.preset, "1: 25 / 5 / 15 x 4") && s.npresets == 2 && s.session == 1 && s.sessions == 4, "fresh preset and cycle");
    n = eb_clink_build(&s, 123456789012345ull, t, sizeof t);
    CHECK(n > 0 && n <= EB_CLINK_MAX_TEXT && n == strlen(t), "built %zu bytes", n);
    CHECK(read_msg(t, &m) && !strcmp(m.v, "1") && !strcmp(m.from, "123456789012345") && !strcmp(m.phase, "idle") && !strcmp(m.running, "0") &&
          !strcmp(m.total, "1500") && !strcmp(m.remaining, "1500") && !strcmp(m.cycle, "1/4") && !strcmp(m.preset, "1: 25 / 5 / 15 x 4") &&
          !strcmp(m.presets, "1: 25 / 5 / 15 x 4;2: 50 / 10 / 30 x 3") && !strcmp(m.media, "stopped"), "fresh message parses back:\n%s", t);

    eb_cycle_start(&p.cy);
    run(&p, 1.0);                                               /* one second in, then paused: started, not idle (1 s is 0 permille of 25 min) */
    eb_cycle_pause(&p.cy);
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.phase == 0 && s2.media == 1 && !s2.running && s2.remaining_s == 1499, "paused after 1 s: focus/pause, not idle (phase %d media %d rem %d)", s2.phase, s2.media, s2.remaining_s);
    eb_pomo_reset(&p);
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.phase == 3 && s2.media == 2 && s2.remaining_s == 1500, "reset is idle/stopped again");
    eb_cycle_start(&p.cy);
    run(&p, 61);
    eb_clink_snapshot(&p, &s);
    n = eb_clink_build(&s, 77, t, sizeof t);
    CHECK(read_msg(t, &m) && !strcmp(m.phase, "focus") && !strcmp(m.running, "1") && !strcmp(m.media, "play") && !strcmp(m.remaining, "1439") &&
          !strcmp(m.total, "1500"), "running message:\n%s", t);
    eb_cycle_pause(&p.cy);
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.media == 1 && !s2.running && s2.phase == 0, "paused = pause, phase kept");
    CHECK(!eb_clink_same(&s, &s2), "pause is a change");
    eb_cycle_start(&p.cy);
    run(&p, 5);
    eb_clink_snapshot(&p, &s);
    run(&p, 3);
    eb_clink_snapshot(&p, &s2);
    CHECK(eb_clink_same(&s, &s2), "the running clock alone is not a change");
    eb_pomo_skip(&p);
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.phase == 1 && s2.total_s == 300 && s2.session == 1, "skip: short break");
    CHECK(!eb_clink_same(&s, &s2), "skip is a change");
    eb_pomo_skip(&p); eb_pomo_skip(&p); eb_pomo_skip(&p); eb_pomo_skip(&p); eb_pomo_skip(&p); eb_pomo_skip(&p);
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.phase == 2 && s2.session == 4 && s2.total_s == 900, "last phase is the long break of session 4/4");
    /* phase end with the next phase waiting: stopped, not fresh */
    eb_pomo_init(&p);
    eb_pomo_set_auto(&p, 0);
    eb_cycle_start(&p.cy);
    p.cy.remaining_ms = 100;
    (void)eb_pomo_tick(&p, 0.2, &d);
    eb_clink_snapshot(&p, &s2);
    CHECK(!s2.running && s2.media == 1 && s2.phase == 1, "waiting for the user after a phase end: pause, short break");
    /* tick box off: idle, stopped */
    eb_pomo_init(&p);
    eb_cycle_start(&p.cy);
    p.on = 0;
    eb_clink_snapshot(&p, &s2);
    CHECK(s2.phase == 3 && !s2.running && s2.media == 2, "timer off is idle");
    /* custom durations */
    eb_pomo_init(&p);
    eb_pomo_set_field(&p, EB_POMO_FOCUS, 40);
    eb_clink_snapshot(&p, &s2);
    CHECK(!strcmp(s2.preset, "custom") && s2.total_s == 2400, "unsaved durations are 'custom'");
    eb_pomo_load_preset(&p, 1);
    eb_clink_snapshot(&p, &s2);
    CHECK(!strcmp(s2.preset, "2: 50 / 10 / 30 x 3"), "second preset recognised");
}

static void test_limits(void)
{
    eb_clink_snap s;
    char t[EB_CLINK_MAX_TEXT + 1], small[40];
    size_t n;
    int i;
    msg m;
    memset(&s, 0, sizeof s);
    s.phase = 0; s.total_s = 86400; s.remaining_s = 86400; s.session = 12; s.sessions = 12; s.npresets = 40;      /* more than 8: only 8 go out */
    for (i = 0; i < EB_CLINK_MAX_PRESETS; i++) memset(s.presets[i], 'a' + i, EB_CLINK_NAME_MAX);
    memset(s.preset, 'z', EB_CLINK_NAME_MAX);
    n = eb_clink_build(&s, 0xFFFFFFFFFFFFFFFFull, t, sizeof t);
    CHECK(n > 0 && n <= EB_CLINK_MAX_TEXT, "worst case fits: %zu bytes", n);
    CHECK(strchr(strstr(t, "presets=") , ';') != NULL, "names joined");
    {   /* count the names */
        const char *p = strstr(t, "presets=") + 8;
        int semi = 0;
        for (; *p && *p != '\n'; p++) semi += *p == ';';
        CHECK(semi == 7, "8 names, 7 separators: %d", semi);
    }
    CHECK(strstr(t, "from=18446744073709551615\n") != NULL, "HWND as unsigned decimal");
    CHECK(read_msg(t, &m), "worst case still reads back");
    /* hostile names inside a snapshot are cleaned when the text is built */
    memset(&s, 0, sizeof s);
    s.npresets = 2; s.sessions = 1; s.session = 1;
    snprintf(s.presets[0], sizeof s.presets[0], "a;b\nc=d");
    snprintf(s.presets[1], sizeof s.presets[1], "x\r\ny");
    snprintf(s.preset, sizeof s.preset, "p\nq");
    n = eb_clink_build(&s, 1, t, sizeof t);
    CHECK(n > 0 && read_msg(t, &m) && !strcmp(m.presets, "a b c=d;x  y") && !strcmp(m.preset, "p q"), "hostile names cleaned: '%s'", t);
    CHECK(eb_clink_build(&s, 1, small, sizeof small) == 0, "a buffer that is too small gives 0, not a cut message");
    CHECK(eb_clink_build(&s, 1, NULL, 10) == 0 && eb_clink_build(&s, 1, t, 0) == 0, "no buffer, no message");
    s.phase = 99; s.media = -4; s.total_s = -5; s.remaining_s = -7;
    n = eb_clink_build(&s, 1, t, sizeof t);
    CHECK(n > 0 && strstr(t, "phase=idle\n") && strstr(t, "media=stopped\n") && strstr(t, "total_s=0\n") && strstr(t, "remaining_s=0\n"), "out-of-range values are clamped");
}

static void test_parser(void)
{
    eb_clink_cmd c;
    char big[400];
    static const char *const good[] = {"cmd=start", "cmd=start\n", "cmd=pause", "cmd=resume", "cmd=skip", "cmd=stop"};
    static const int good_id[] = {EB_CLC_START, EB_CLC_START, EB_CLC_PAUSE, EB_CLC_RESUME, EB_CLC_SKIP, EB_CLC_STOP};
    static const char *const bad[] = {
        "", "\n", "cmd", "cmd=", "=start", "cmd=START", "cmd=Start", "cmd= start", "cmd=start ", " cmd=start", "cmd = start", "cmd=starts", "cmd=sta",
        "cmd=start\r\n", "cmd=start\r", "cmd=start\n\n", "\ncmd=start", "cmd=start\n\ncmd=stop", "cmd=start\ncmd=stop", "cmd=start\ncmd=start",
        "cmd=start\nv=1", "cmd=start\nname=x", "cmd=start\nfoo=bar", "foo=bar", "foo=bar\ncmd=start", "v=1\ncmd=start", "cmd=start;cmd=stop", "cmd=start\tx",
        "cmd=preset", "cmd=preset\nname=", "cmd=preset\nname=a;b", "cmd=preset\nname=0123456789012345678901234", "cmd=preset\nname=x\nname=y",
        "name=x", "name=x\ncmd=start", "cmd=run", "cmd=preset\nname=x\ncmd=preset", "cmd=start\x01", "cmd=\x7F", "cmd=start\n=", "cmd=start\n=x", "cmd=start\nname",
        "cmd=start&&calc.exe", "cmd=start\ncmd=C:\\Windows\\notepad.exe", "cmd=../../start", "cmd=%s%s%s", "cmd=\xFF\xFE"};
    size_t i;
    for (i = 0; i < sizeof good / sizeof *good; i++)
        CHECK(parse(good[i], &c) && c.cmd == good_id[i] && !c.name[0], "good '%s'", good[i]);
    for (i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(!parse(bad[i], &c) && c.cmd == 0, "bad #%zu '%s' must be refused", i, bad[i]);
    CHECK(parse("cmd=preset\nname=1: 25 / 5 / 15 x 4", &c) && c.cmd == EB_CLC_PRESET && !strcmp(c.name, "1: 25 / 5 / 15 x 4"), "preset with name");
    CHECK(parse("name=abc\ncmd=preset\n", &c) && c.cmd == EB_CLC_PRESET && !strcmp(c.name, "abc"), "keys in any order");
    CHECK(parse("cmd=preset\nname=012345678901234567890123", &c) && strlen(c.name) == 24, "a 24 byte name is the limit");
    CHECK(eb_clink_parse_cmd("cmd=start\0", 10, &c) && c.cmd == EB_CLC_START, "one closing NUL (sender counted it) is accepted");
    CHECK(!eb_clink_parse_cmd("cmd=start\0\0", 11, &c), "two NULs are refused");
    CHECK(!eb_clink_parse_cmd("cmd=sta\0rt", 10, &c), "a NUL inside is refused");
    CHECK(!eb_clink_parse_cmd("\0", 1, &c), "only a NUL is refused");
    CHECK(!eb_clink_parse_cmd(NULL, 9, &c) && !eb_clink_parse_cmd("cmd=start", 0, &c), "NULL and length 0");
    memset(big, 'a', sizeof big); memcpy(big, "cmd=start\nname=", 15); big[255] = 0;
    CHECK(!eb_clink_parse_cmd(big, 255, &c), "long garbage");
    memset(big, ' ', sizeof big);
    memcpy(big, "cmd=start\n", 10);
    CHECK(!eb_clink_parse_cmd(big, 256, &c), "padding is refused");
    memset(big, 'a', 257);
    CHECK(!eb_clink_parse_cmd(big, 257, &c), "257 bytes are refused before reading");
    CHECK(!eb_clink_parse_cmd("cmd=start", 257, &c), "length over the limit is refused even if the text is short");
    /* the parser only reads len bytes: text without a NUL, cut at len */
    { char x[9] = {'c','m','d','=','s','t','a','r','t'}; CHECK(eb_clink_parse_cmd(x, 9, &c) && c.cmd == EB_CLC_START, "no terminating NUL needed"); CHECK(!eb_clink_parse_cmd(x, 8, &c), "cut at len: 'cmd=star'"); }
    /* random bytes: never crash, and whatever is accepted is one of the known commands */
    {
        unsigned x = 12345;
        int k, acc = 0;
        for (k = 0; k < 200000; k++) {
            unsigned char b[40];
            size_t n = (size_t)(x >> 8) % 40, j;
            for (j = 0; j < n; j++) { x = x * 1103515245u + 12345u; b[j] = (unsigned char)(x >> 16); }
            x = x * 1103515245u + 12345u;
            if (eb_clink_parse_cmd(b, n, &c)) { acc++; CHECK(c.cmd >= EB_CLC_START && c.cmd <= EB_CLC_PRESET, "accepted garbage"); }
        }
        CHECK(acc == 0, "random bytes accepted: %d", acc);
        for (k = 0; k < 200000; k++) {                       /* mutate a good message: one byte changed or dropped */
            char g[40];
            size_t n = (size_t)snprintf(g, sizeof g, "cmd=preset\nname=abc\n"), pos = (size_t)(x >> 8) % n;
            x = x * 1103515245u + 12345u;
            g[pos] = (char)(x >> 16);
            if (eb_clink_parse_cmd(g, n, &c) && c.cmd == EB_CLC_PRESET) CHECK(!strchr(c.name, ';') && strlen(c.name) <= 24, "mutated message gave a bad name");
        }
    }
}

static void test_apply(void)
{
    eb_pomo p;
    eb_clink_cmd c;
    char buf[80];
    eb_pomo_init(&p);
    CHECK(parse("cmd=start", &c) && eb_clink_apply(&p, &c) && p.cy.running, "start");
    CHECK(parse("cmd=pause", &c) && eb_clink_apply(&p, &c) && !p.cy.running, "pause");
    CHECK(parse("cmd=resume", &c) && eb_clink_apply(&p, &c) && p.cy.running, "resume");
    CHECK(parse("cmd=start", &c) && eb_clink_apply(&p, &c) && p.cy.running, "start twice stays running (not a toggle)");
    CHECK(parse("cmd=skip", &c) && eb_clink_apply(&p, &c) && p.cy.index == 1 && p.cy.running, "skip");
    CHECK(parse("cmd=stop", &c) && eb_clink_apply(&p, &c) && p.cy.index == 0 && !p.cy.running, "stop");
    CHECK(parse("cmd=pause", &c) && eb_clink_apply(&p, &c) && !p.cy.running, "pause twice stays paused");
    CHECK(parse("cmd=preset\nname=2: 50 / 10 / 30 x 3", &c) && eb_clink_apply(&p, &c) && p.cy.cfg.focus_min == 50 && p.cy.cfg.sessions == 3, "preset 2");
    CHECK(parse("cmd=preset\nname=1: 25 / 5 / 15 x 4", &c) && eb_clink_apply(&p, &c) && p.cy.cfg.focus_min == 25, "preset 1");
    snprintf(buf, sizeof buf, "cmd=preset\nname=2: 50 / 10 / 30 x 3 ");
    CHECK(parse(buf, &c) && !eb_clink_apply(&p, &c) && p.cy.cfg.focus_min == 25, "a name with one extra space does not match");
    CHECK(parse("cmd=preset\nname=2: 50 / 10 / 30 x 4", &c) && !eb_clink_apply(&p, &c), "a name that is not a preset does nothing");
    CHECK(parse("cmd=preset\nname=Rain", &c) && !eb_clink_apply(&p, &c), "the noise presets are not reachable");
    CHECK(parse("cmd=preset\nname=2: 50 / 10 / 30 X 3", &c) && !eb_clink_apply(&p, &c), "case matters");
    p.on = 0;
    CHECK(parse("cmd=start", &c) && !eb_clink_apply(&p, &c) && !p.cy.running, "tick box off: commands do nothing, the box is never switched on");
    CHECK(p.on == 0, "tick box stays off");
}

static void test_sending(void)
{
    eb_pomo p;
    eb_clink c;
    double t;
    int sent, i;
    msg m;
    eb_pomo_init(&p);

    /* off: nothing, however long and whatever happens */
    memset(&rec, 0, sizeof rec);
    eb_clink_init(&c, rec_send, NULL);
    eb_cycle_start(&p.cy);
    for (t = 1.0, i = 0; i < 2000; i++, t += 0.06) {
        if (i % 50 == 0) eb_pomo_skip(&p);
        eb_clink_tick(&c, 0, &p, 1, t);
    }
    CHECK(rec.n == 0, "switch off: %d messages", rec.n);
    {
        eb_clink_cmd cc; (void)cc;
        eb_pomo q; eb_pomo_init(&q);
        CHECK(!eb_clink_command(&c, 0, EB_CLINK_MAGIC_CMD, "cmd=start", 9, &q, 5.0) && !q.cy.running, "switch off: commands are not handled");
    }

    /* on: the first state goes out at once, then only changes and the 30 s re-sync */
    memset(&rec, 0, sizeof rec);
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);                                           /* stopped */
    sent = 0;
    for (t = 100.0, i = 0; i < 1000; i++, t += 0.06) {          /* 60 s of a stopped timer */
        run(&p, 0.0);
        sent += eb_clink_tick(&c, 1, &p, 42, t);
    }
    CHECK(sent == 1 && rec.n == 1, "stopped timer: one message, no re-sync (%d)", rec.n);
    CHECK(read_msg(rec.last, &m) && !strcmp(m.from, "42") && !strcmp(m.media, "stopped"), "first message content");

    eb_cycle_start(&p.cy);                                      /* start: one message within a tick */
    rec.n = 0;
    sent = 0;
    for (i = 0; i < 1500; i++, t += 0.06) {                     /* 90 s running */
        run(&p, 0.06);
        sent += eb_clink_tick(&c, 1, &p, 42, t);
    }
    CHECK(rec.n == 3, "90 s running: start + re-syncs at 30 s and 60 s = 3 messages (%d)", rec.n);
    CHECK(read_msg(rec.last, &m) && !strcmp(m.running, "1") && !strcmp(m.media, "play"), "last message is a running state");

    /* pause, resume, skip, preset: one message each, no more */
    rec.n = 0;
    t += 1.0; eb_cycle_pause(&p.cy);  eb_clink_tick(&c, 1, &p, 42, t);
    CHECK(rec.n == 1 && read_msg(rec.last, &m) && !strcmp(m.media, "pause"), "pause");
    for (i = 0; i < 100; i++) { t += 0.06; eb_clink_tick(&c, 1, &p, 42, t); }
    CHECK(rec.n == 1, "paused: no re-sync (%d)", rec.n);
    t += 1.0; eb_cycle_start(&p.cy);  eb_clink_tick(&c, 1, &p, 42, t);
    CHECK(rec.n == 2, "resume");
    t += 1.0; eb_pomo_skip(&p);       eb_clink_tick(&c, 1, &p, 42, t);
    CHECK(rec.n == 3 && read_msg(rec.last, &m) && !strcmp(m.phase, "short"), "skip");
    t += 1.0; eb_pomo_load_preset(&p, 1); eb_clink_tick(&c, 1, &p, 42, t);
    CHECK(rec.n == 4 && read_msg(rec.last, &m) && !strcmp(m.preset, "2: 50 / 10 / 30 x 3"), "preset change");
    t += 1.0; eb_pomo_set_field(&p, EB_POMO_FOCUS, 55); eb_clink_tick(&c, 1, &p, 42, t);
    CHECK(rec.n == 5 && read_msg(rec.last, &m) && !strcmp(m.preset, "custom"), "settings change");
    /* a phase that ends by itself */
    eb_pomo_init(&p); eb_cycle_start(&p.cy); p.cy.remaining_ms = 200;
    t += 1.0; eb_clink_tick(&c, 1, &p, 42, t);
    rec.n = 0;
    { eb_phase d; t += 1.0; (void)eb_pomo_tick(&p, 0.3, &d); eb_clink_tick(&c, 1, &p, 42, t); }
    CHECK(rec.n == 1 && read_msg(rec.last, &m) && !strcmp(m.phase, "short"), "phase end");

    /* never faster than 0.5 s, even when the state flips at every tick */
    memset(&rec, 0, sizeof rec);
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    sent = 0;
    for (t = 500.0, i = 0; i < 1000; i++, t += 0.06) {          /* 60 s */
        eb_pomo_toggle(&p);
        sent += eb_clink_tick(&c, 1, &p, 1, t);
    }
    CHECK(sent <= 121 && sent > 50, "flipping state: %d messages in 60 s (limit 2 per second)", sent);
    CHECK(rec.max_len <= EB_CLINK_MAX_TEXT, "every message within 1024 bytes");

    /* nobody listening: the sender is still called once per message, never in a loop (FindWindowW is inside the sender) */
    memset(&rec, 0, sizeof rec);
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    for (t = 900.0, i = 0; i < 500; i++, t += 0.06) eb_clink_tick(&c, 1, &p, 1, t);
    CHECK(rec.n == 1, "an unchanged state is not retried (%d)", rec.n);

    /* switched off and on again: the state goes out at once on the way back */
    rec.n = 0;
    for (i = 0; i < 20; i++, t += 0.06) eb_clink_tick(&c, 1, &p, 1, t);
    t += 5.0;                                                    /* five seconds with no tick call: the switch was off */
    eb_clink_tick(&c, 1, &p, 1, t);
    CHECK(rec.n == 1, "back on: sends the state again (%d)", rec.n);
    CHECK(!eb_clink_tick(&c, 1, &p, 1, t + 0.06) && rec.n == 1, "and not twice");
    /* a NaN or negative clock sends nothing */
    CHECK(!eb_clink_tick(&c, 1, &p, 1, -1.0) && !eb_clink_tick(&c, 1, &p, 1, 0.0 / 0.0), "bad clock");
    /* no sender: nothing, no crash */
    { eb_clink z; memset(&z, 0, sizeof z); CHECK(!eb_clink_tick(&z, 1, &p, 1, 5.0), "no sender"); }
}

static void test_rate(void)
{
    eb_pomo p;
    eb_clink c;
    int ok, i;
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    /* five in a second pass, the sixth does not, one is let through when the oldest is a second old */
    ok = 0;
    for (i = 0; i < 5; i++) ok += eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, i & 1 ? "cmd=pause" : "cmd=start", i & 1 ? 9 : 9, &p, 10.0 + i * 0.1);
    CHECK(ok == 5, "five commands in 0.4 s: %d applied", ok);
    CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=skip", 8, &p, 10.5) && p.cy.index == 0, "the sixth within a second is ignored");
    CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=skip", 8, &p, 10.99) && p.cy.index == 0, "still ignored at 0.99 s");
    CHECK(eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=skip", 8, &p, 11.01) && p.cy.index == 1, "allowed again after a second");
    /* a flood of 10000 in one second applies at most five */
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    ok = 0;
    for (i = 0; i < 10000; i++) ok += eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=skip", 8, &p, 50.0 + i * 0.0001);
    CHECK(ok == 5, "flood of 10000: %d applied", ok);
    /* garbage counts too: it cannot be used to avoid the limit, and it cannot be used to starve... only to waste its own five */
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    for (i = 0; i < 5; i++) (void)eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "garbage", 7, &p, 70.0 + i * 0.01);
    CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=start", 9, &p, 70.1) && !p.cy.running, "garbage uses the budget");
    /* wrong magic, too long, clock back */
    eb_clink_init(&c, rec_send, NULL);
    eb_pomo_init(&p);
    CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_STATE, "cmd=start", 9, &p, 80.0) && !p.cy.running, "wrong magic (our own COMP) is ignored");
    CHECK(!eb_clink_command(&c, 1, 0x434F4D43ull + (1ull << 32), "cmd=start", 9, &p, 80.0) && !p.cy.running, "magic with a high bit set is ignored");
    CHECK(!eb_clink_command(&c, 1, 0, "cmd=start", 9, &p, 80.0), "magic 0");
    { char big[300]; memset(big, 'a', sizeof big); memcpy(big, "cmd=start\n", 10);
      CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, big, 257, &p, 80.0) && !p.cy.running, "257 bytes are ignored"); }
    CHECK(eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=start", 9, &p, 80.0) && p.cy.running, "a good one still works afterwards (the refused ones used no budget)");
    CHECK(!eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=pause", 9, &p, -3.0) && p.cy.running, "negative clock");
    eb_clink_init(&c, rec_send, NULL);
    for (i = 0; i < 5; i++) (void)eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=start", 9, &p, 100.0);
    CHECK(eb_clink_command(&c, 1, EB_CLINK_MAGIC_CMD, "cmd=pause", 9, &p, 5.0) && !p.cy.running, "a clock that went back does not freeze the commands");
}

int main(void)
{
    test_names();
    test_snapshot_and_text();
    test_limits();
    test_parser();
    test_apply();
    test_sending();
    test_rate();
    printf("test_clink: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
