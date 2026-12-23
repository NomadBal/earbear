# Companion link

Optional, off by default (Settings > Window > Companion link). It lets a small desktop pet program, the Companion
(0.1.0-b51 or later), see what the built-in timer is doing and send a few simple commands back.

## What it does and does not touch

- It uses ordinary window messages (`WM_COPYDATA`) between two normal desktop programs and nothing else.
- Sending: `FindWindowW(L"CompanionPetWindow", NULL)` once per message, then `SendMessageTimeoutW` to that window with
  `SMTO_ABORTIFHUNG` and a 200 ms timeout. If the window is not there, nothing happens: no retry, no log line.
- Receiving: `WM_COPYDATA` on EarBear's own main window.
- Not used: hooks, injection, `OpenProcess`, reading or writing another process's memory, process or window
  enumeration, shared memory, pipes, sockets, the network, files. Nothing is written to disk by this feature. It does not
  look at, and cannot tell, any program other than the Companion.
- When the switch is off: no `FindWindowW`, no message, incoming commands are not looked at. The cost is one integer test
  per timer tick (60 ms).
- Build without it: `make exe EARBEAR_COMPANION_LINK=0`. The file `src/companion_link.c`, the call sites and the Settings row are
  then not compiled; the exe has no `SendMessageTimeoutW` import. With the switch compiled out the `companion_link=` key is
  neither read nor written.
- Privilege levels: if one of the two programs runs as administrator and the other does not, Windows blocks the messages
  (UIPI). This is not worked around (no `ChangeWindowMessageFilter`); run both at the same level.

## When EarBear sends

Only when something changed: start, pause, resume, skip, a phase ending, a preset change, a settings change (durations, the
tick box), or the link being switched on. One re-sync message every 30 s while the timer runs. Never two messages closer than
0.5 s. The clock ticking down is not a change.

## State message, EarBear to Companion

`COPYDATASTRUCT.dwData = 0x434F4D50` ("COMP"), `lpData` = UTF-8 text, `cbData` = its length (no terminating NUL), at most
1024 bytes. Lines `key=value` ending with `\n`, in this order:

```
v=1
from=<EarBear main window handle, unsigned decimal>
phase=focus|short|long|idle
running=0|1
total_s=<length of the current phase, seconds>
remaining_s=<seconds left, rounded up like the on-screen clock>
cycle=<focus session>/<sessions in the cycle>
preset=<name of the current preset, or "custom">
presets=<name1>;<name2>
media=play|pause|stopped
```

- `phase=idle` and `media=stopped`: the timer is off (tick box) or fresh (nothing started since the last reset).
- `media=play`: running. `media=pause`: started but not running (paused, or waiting for you after a phase when
  "start the next phase by itself" is off).
- The timer has two presets. Their names are made from the slot and the durations, for example `1: 25 / 5 / 15 x 4`;
  they change when the durations of a preset are saved. At most 8 names of at most 24 bytes are ever sent; `;` and
  control characters are replaced by spaces.
- `preset=custom` means the current durations are not one of the two presets (not accepted by `cmd=preset`).

## Commands, Companion to EarBear

`dwData = 0x434F4D43` ("COMC"), UTF-8 text, at most 256 bytes, to EarBear's main window (the `from` handle):

```
cmd=start|pause|resume|skip|stop|preset
name=<preset name as sent in presets=>      (only with cmd=preset, and required there)
```

- `start` and `resume` start the clock, `pause` stops it (none of them toggles); `skip` goes to the next phase; `stop`
  goes back to the first focus session, stopped. A command does nothing while the timer's tick box is off (the box is
  never switched on from outside).
- Strict parser: lines separated by `\n` (one closing `\n`, or one closing NUL, is fine; `\r`, tabs, empty lines, other
  control bytes, spaces around `=`, duplicate keys and unknown keys make the whole message ignored). `name` must match a
  preset exactly (byte for byte, as in the last `presets=` line). Nothing in a payload is ever run, opened or used as a path.
- Rate limit: more than 5 commands in one second are ignored (messages that are refused for being malformed count too).
- The sender is not authenticated: any program on the same desktop and privilege level can send these messages. The worst
  a stranger can do is what the buttons of the timer do (start, pause, skip, stop, load one of two presets) or flood the
  limit; it cannot reach anything else. Keep the switch off if that matters.
- The reply path is only the `from` handle; EarBear never answers a command.

## Tests

`tests/test_clink.c` (native, ASan + UBSan): text round trip, the limits (8 names, 24 bytes, 1024 bytes, hostile names),
the strict parser (about 50 refused forms and 400000 random and mutated messages), the exact preset match, the send rules
(only on change, re-sync every 30 s, never faster than 0.5 s, nothing when the switch is off), and the command rate limit.
The Windows glue (`FindWindowW`, `SendMessageTimeoutW`) is a few lines and is checked through the exe's import list.
It has not been run against a real Companion or on a real Windows desktop.
