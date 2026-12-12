# Input: supers with two thumbs (Chord Assist)

The game's own command reader (`foit_rt.cpp`, `composeSample`) counts **PP / KK / PPP / KKK** (the buttons of every super) only when the
buttons go down within **one tick** of each other.  On a keyboard that is easy; with two thumbs on a phone the buttons usually land 2-3
ticks apart (33-50 ms), so the super did not come out and the first button's normal did instead.

Measured with the real Filia (Fenrir Drive, `623 + PP`), the two punches `n` ticks apart:

| ticks apart | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| before | super | super | normal | normal | normal | normal |
| Chord Assist (3) | super | super | super | super | normal | normal |

`src/core/chord_assist.*` sits between the pad and the fight (the raw buttons of one local player, once per tick; the simulation and what a
netplay peer receives are untouched):

* only while the fighter has **at least one bar** of meter (no bar = no delay at all, no super to miss);
* the first attack button of a group (punches LP/MP/HP, kicks LK/MK/HK) that goes down alone is held back up to **3 ticks**;
* another button of the same group inside that time -> both go out on the same tick (a chord);
* otherwise the held-back press goes out when the time is up; a tap shorter than that is still delivered (one tick);
* directions, Start, the other group and a second button while the first is already out are never delayed.

The cost is 3 ticks (50 ms at 60 ticks/s) on a lone attack press while a bar is available.  Setting: `ZD_CHORD_ASSIST` in the `[options]` section
of the save, `0` (off) to `6` ticks, default `3`.  Tests: `zdroid_chord_tests` (logic; with `ZDROID_TEST_CHARS=<characters folder>` it also
drives the real Filia super through the real fight).

# Keyboard and gamepads (PC / Linux / R36H)

The desktop builds (Linux x86-64, the R36H handheld, a PC) let each of the two local players rebind the keyboard and the gamepad, choose which
gamepad drives whom, and set the window.  Everything is in **Help & Options -> Controls / Choose Controllers / Video Settings**.  The rules are
in `src/core/pc_input.*` (no SDL, tested on every CI run: `zdroid_pcinput_tests`); the SDL side is `src/app/pc_host.*`
(`zdroid_pchost_tests`, dummy video driver) and the screen is `src/app/controls_screen.*`.  The Android build (**ZGirlsMobile**; the desktop and console builds are **ZGirlsLoader**) opens the same Controls screen (for a Bluetooth / USB keyboard or gamepad: tap a line, then press
the key or button), with an extra **Touch layout** line that goes to the on-screen pad's editor (the same one as Extras -> Touch Controls).
The old plain summary of the keys ("remapping is not implemented yet") is gone.

## Defaults (what the loader always did)

| Action | Player 1 | Player 2 | Gamepad (any player) |
|---|---|---|---|
| Up / Down / Left / Right | W S A D | arrow keys | d-pad or left stick |
| LP / MP / HP | J K L | 1 2 3 (or keypad 1 2 3) | A B X |
| LK / MK / HK | U I O | 4 5 6 (or keypad 4 5 6) | Y, L1, R1 |
| Start | Enter, Space, R | - | Start |

While player 2 is the CPU, player 2's direction keys (the arrows) also move player 1, so one person can use either hand.

## The Controls screen

It is the game's own option list: `MediumOptions` of `Options.gbs` drawn by the real OtterUI runtime (`src/app/otter_list.*`) over the menu's scenery - same frame, selector bar,
arrows and font as the game's Options.  Without the game data (or in a build without OtterUI) a plain pixel-font version of the same screen shows instead.

Pages: **Player 1**, **Player 2**, **Gamepads** - the first line ("Page") changes it with LEFT / RIGHT, and Tab or L1 / R1 on a pad does too.  Each action has three key slots and two gamepad slots:
the second line ("Input": Key 1-3, Pad 1-2) picks which slot the 11 action lines show and edit (LEFT / RIGHT on any action line moves it too).

* Move with the arrows / d-pad (or click / tap a line), **Enter** / **A** starts the capture (the value turns red and the line pulses yellow), then press the new key or gamepad button / stick direction
  (also the triggers).  **Esc** cancels a key capture; a gamepad capture cancels by itself after 8 s.
* **Del** or **Backspace** clears the slot.  A key (or pad input) can drive only one action of a player: binding it takes it from the action that had
  it, and the screen says which one lost it.
* Reserved keys cannot be bound: Esc, Backspace, Del, F1-F3, F11, F12.
* "Default keys" / "Default pad" restore that player's defaults.
* **Gamepads**: the pads SDL found (hot-plug works), an *Auto / None / <pad>* choice for each player (Auto = the first pad nobody else uses, so two
  pads plugged in are player 1 and player 2 with no setup), the stick sensitivity (4000-30000, default 12000) and a live read-out of what each
  player's pad presses.  Two identical pads are told apart as `<id>` and `<id>#2`.
* A pad SDL has no mapping for (RK3326 handhelds report raw buttons) is read as South, East, West, North, Select, Start, L1 = button 8, R1 = button 9
  plus the hat and the first stick.

Changes are written at once to `pc_input.ini` in the app's folder (`~/.local/share/bodriodroid/zgirls/` on Linux) and used by the next frame of a match.
The file is plain text, one line per action and player: `key.p1.lp=13,0,0` is three key slots as SDL scancodes (0 = empty; 13 = J), and `pad.p1.up=11,102` is
two pad slots: 0-20 is an SDL game controller button (11 = d-pad up), 100 + 2 x axis (+1 for the positive direction) is a stick or trigger direction (102 = left
stick up), -1 = empty.  `padid.p1=<guid>` pins a pad (`none` = no pad) and `threshold=` is the stick sensitivity.  A missing or broken line keeps its default, and
a reserved key never loads.

## Video

**Help & Options -> Video Settings** (saved in the same `[options]` section as every setting): display mode (window / full screen), window size
(640x360 ... 2560x1440, always 16:9 inside), VSync, integer scaling (whole-number sizes with black bars) and an FPS counter.  They apply at once.

| Key | Does |
|---|---|
| **F11** / **Alt+Enter** | full screen on / off (the Video page follows) |
| **F12** | screenshot of the whole window to `screenshots/zgirls_<date>_<time>.png` in the app's folder |
| **F3** | FPS counter on / off |

Command line: `--fullscreen`, `--windowed`, `--size WxH` (this run only; the saved choice is untouched until you change a setting), `--help`, `--version`.
On the R36H (`ZDROID_R36H=1`, KMSDRM) the window is always full screen.
