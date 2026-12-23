<p align="center"><img src="docs/earbear.png" width="128" alt="EarBear icon"></p>

<h1 align="center">EarBear</h1>

<p align="center"><b>Offline ambient noise for Windows. One 400 KB file. Nothing to install, nothing to sign in to, nothing that phones home.</b></p>

<p align="center"><img src="docs/screenshots/dark.png" width="640" alt="EarBear, dark theme"></p>

EarBear generates focus, sleep and masking sound on the spot, from ten frequency bands you can shape with your fingertips. No streams, no
playlists, no loops that start to repeat after an hour: the noise is synthesised in real time, so it never runs out, works on a plane,
and uses almost no CPU.

## Why you will keep it open

- **You tune the sound, not just pick it.** Ten bands from 32 Hz to 16 kHz, one slider each. Start from a preset and bend it until
  it sits right for your room, your headphones and your ears.
- **A full desk in one small window.** Ambient presets, a Pomodoro timer, a sleep timer and a time chime, side by side, with no
  settings maze.
- **Made to be left running.** Gentle fade-in, a volume that never jumps, even loudness from one preset to the next, and a limiter
  at the end of the chain. It is built so that the one thing it must never do is startle you.
- **It stays out of your way.** Media keys and headset buttons play and pause it, a global shortcut works from any program, and a
  compact player is a thin strip with play and volume.
- **It asks nothing of you.** No account, no network, no installer, no admin rights, no background service.

## The sound

Sixteen presets, from the classics to scenes: Brown, Pink, White, Grey, Infra, Ultra, Voice mask, Sea, Rain, Train, Airplane,
Fireplace, Heartbeat, Storm, Sweep and Random. Save up to ten of your own, with names. Switching presets glides instead of cutting.

Everything is made of the same ten bands, so every preset is also a starting point. Drag a band, nudge all of them up or down with
one button, reset to flat with another. The bands can also animate by themselves, as a travelling wave or as random pulses, dipping or peaking.

<p align="center"><img src="docs/screenshots/extended-options.png" width="860" alt="Extended options: binaural beats, waves, rhythm"></p>

Open the extended options for the layers that turn noise into a place:

- **Binaural beats** with Delta, Theta, Alpha, Beta and Gamma presets, and your own carrier, beat and level (needs headphones).
- **Waves**, a slow swell with its own depth and period, for a sea that breathes.
- **Rhythm**: single and double pulses, a train, a heartbeat, drops, crackle and thunder.

## Time, handled

<p align="center"><img src="docs/screenshots/pomodoro.png" width="860" alt="Pomodoro timer panel"></p>

**Pomodoro** in a side panel: focus, short and long breaks, sessions, a ring or a pie that empties, and a cycle bar that shows
where you are in the round. Durations, sounds and two saved presets are one click away; the sound of the break comes out of the
same audio stream as the noise, so nothing fights for your headphones.

**Sleep timer** with +5 m, +30 m, +1 h, +2 h, a typed time ("90", "1:30", "2h") and a seven-segment clock. The last fifth of the
time is a slow wind-down, so the sound leaves before you do.

**Time chime** every N minutes (Bell, Glass, Marimba or Bowl), for the moments when you want to be reminded of time without
looking at it. The noise ducks while it rings.

**Export** any sound to a WAV file of 5, 10 or 30 minutes, to take it where there is no Windows.

## Five looks, same layout

Every theme has exactly the same controls in exactly the same places, so changing the look never changes your habits.
Dark, Light, OLED (true black for dark rooms and OLED screens), Auto (follows Windows) and Retro cozy.

<table align="center">
<tr>
<td align="center"><img src="docs/screenshots/light.png" width="420" alt="Light theme"><br>Light</td>
<td align="center"><img src="docs/screenshots/oled.png" width="420" alt="OLED theme"><br>OLED</td>
</tr>
<tr>
<td align="center"><img src="docs/screenshots/retro-cozy.png" width="420" alt="Retro cozy theme"><br>Retro cozy</td>
<td align="center"><img src="docs/screenshots/sleep-timer-retro.png" width="420" alt="Retro cozy with the sleep timer running"><br>Retro cozy, sleep timer running</td>
</tr>
</table>

**Retro cozy** is the soft one: pastel pixel-art buttons on warm grey, hand-shaped corners, a chunky seven-segment clock, and
knobs that squish into little diamonds when you hold them. It is the same program, dressed for a lamp-lit evening.

## Yours to set

<p align="center"><img src="docs/screenshots/settings.png" width="860" alt="Settings panel next to the player"></p>

Settings open in a panel next to the player and fold into four short sections, so you see only what you came for: the theme, how
the window behaves (start with Windows, close to the tray, start hidden in the tray, always on top, or on top only in the compact
view), the audio (media keys, pause when the output device changes, keep the PC or just the screen awake, a global play/pause
shortcut) and the export length.

## Small when you need it

<p align="center"><img src="docs/screenshots/compact.png" width="362" alt="Compact view"></p>

The compact view keeps play, volume and the way back. Keep it on top of other windows, and it remembers its own place on the
screen, separate from the full window.

## Built with care

This is the part you do not see until something goes wrong, and the reason it should not.

- **Checked, not hoped.** The sound engine, the settings, the timers and the drawing code run in unit tests under address and
  undefined-behaviour sanitizers. Parsers are fuzzed. A scripted monkey clicks the real program at random.
- **Measured loudness.** Presets are balanced by A-weighted loudness, the way the ear hears, not by a flat meter, so one preset does
  not jump out after another.
- **Safe by design.** Volume is capped when it starts, rises slow above 75%, and fades in. Settings are written at most once a
  minute and through a temporary file, so a crash cannot leave half a file behind.
- **Private by construction.** The program imports no network library at all, and you can check the import list yourself. It does
  not read, hook or change any other program, and it has no installer to leave things behind. To remove it, delete the exe and one
  folder.
- **No surprises.** The same controls in every theme, the same keys everywhere: Space plays and pauses, Left and Right change the
  volume, Up and Down move every band (Ctrl for fine steps, Shift for big ones), the mouse wheel over a bar moves that bar, and
  Ctrl+Q quits. Ctrl+Alt+N plays and pauses from anywhere.
- **Honest about its limits.** Tested by hand on Windows 11. `docs/FEATURE_PARITY.md` lists what is proven by tests and what needs
  a real Windows run.

## Get it

Download `earbear-<version>.exe` from the Releases page and start it. That is the whole installation.

To remove it, close it and delete the exe and the `%LOCALAPPDATA%\EarBear\win` folder, which holds only your settings and a log.

## Build (Linux, MinGW-w64)

```sh
make test   # unit tests of the pure modules, native gcc with sanitizers
make exe    # build/earbear-<version>.exe
```

Fuzz entries are in `tests/fuzz/` and `tests/fuzz_monkey.c`.

| Path | What it is |
| --- | --- |
| `src/` | Source. Pure modules (engine, fft, rng, app, settings, wavfile, gfx, canvas, theme, view, panel, cycle, pomo) have no Windows code; the rest is the Win32 shell (`main.c`, audio, tray, media session, hotkeys) |
| `tests/` | Unit tests of the pure modules, fuzz entries |
| `res/` | Version resource and manifest (DPI aware) |
| `assets/` | The icon |
| `tools/` | Helper tools (icon drawing, wav dump, checks) |
| `docs/` | Architecture, feature checklist, screenshots |
| `CHANGELOG.txt` | Version history |

Code written with the help of an AI assistant (Hermes Agent); every change is reviewed and tested by the maintainer.

## License

EarBear is free software, released under the GNU General Public License, version 3 or (at your option) any later version.
See [LICENSE](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
