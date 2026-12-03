# CLEPSYDRA

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="CLEPSYDRA boot screen: a clay water clock; its drops fall as one stream, fork into two, four, then scatter: the fig tree of the dripping tap, drawn in drops">
  <img src="docs/screenshots/home.png" width="320" alt="HOME page: six taps on a pipe, a drop falling from each one as it drips, the selected tap boxed">
</p>
<p align="center">
  <img src="docs/screenshots/seq.png" width="320" alt="SEQ page: the fig tree (the logistic map's bifurcation diagram), a line where the tap drips on it">
  <img src="docs/screenshots/edit.png" width="320" alt="EDIT page: the drum struck alone, its loudness dying away">
</p>

> [!WARNING]
> **Not tested on a real FM‑1 yet.** CLEPSYDRA has only been tested on a computer. Install it on your FM‑1 at your own
> risk, and keep the stock firmware or another firmware ready to flash back.

CLEPSYDRA is a **drum machine** for the **M‑VAVE FM‑1**, made of **six dripping taps**. A clepsydra is a water clock:
the Greeks kept time by the drops. Here every tap is a drum, and it drips by the **dripping faucet of chaos physics**
(the logistic map). Nothing plays a melody: it is percussion only, made for rhythm exploration.

**Turn a tap's FLOW** and its drops go from **STEADY** (straight time) to **SWING** (long-short, 50 % to 66 %), to
**FOUR** (a four-drop groove), **EIGHT**, and on into **CHAOS**, with windows of **THREE**, FIVE and SIX inside it.
However wildly it drips, **a tap keeps its PULSE on average**, so it stays with the bar. And **a drop that waited
longer is bigger**: it plays louder (SIZE).

- **Six taps, eleven drums**, synthesised, no samples: KICK, SNARE, CLAP, HAT, TOM, WOOD, BELL, SHAKER, DROP (a water
  drop's rising bloop), ZAP, STATIC. ALGORITHM picks a tap's drum; EDIT shapes it; hold EDIT for a new one.
- **The keys play the water**: four keys for each tap, **STEADY, SWING, FOUR, CHAOS**; press the lit one again to mute
  it. The top three are held moves: **FLOOD** (every tap into chaos: a fill), **STILL** (everything straight) and
  **HUSH** (the selected tap alone). The keys light up as their taps drip.
- **REC freezes the water**: the last LOOP bars you heard (1 to 16) come back again and again. REC again: it thaws
  and flows on. **SEL shakes** a tap: a new pattern from the same FLOW (hold SEL: all six).
- **The FIG TREE** (SEQ): the logistic map's bifurcation diagram, and where the tap drips on it. GRID snaps the drops
  (or leaves them FREE: real swing), OFFSET moves a tap (OCT- / OCT+ too).
- **SPRAY** (ARP): a drop may splash into droplets, rolls and ratchets. **The VALVE** (ENV): a build-up that opens
  every tap's FLOW over 1 to 32 bars, then snaps shut. **The TIDE** (LFO): a slow sine in bars on one thing of one
  tap, all of them, or all of them in a wave.
- **FX**: ECHO and ROOM, each tap with its own sends; DRIVE.
- **Dinghy inside**: MIDI clock sync (a DAW's START opens the taps on its downbeat), MIDI out (every drop, on General
  MIDI drum notes) and in, USB audio, FM‑1 Mirror, the backup page.
- **8 kits and 8 USER slots** that SAVE keeps.
- **Every button has one job**, one page each, no menus inside menus.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.1.1** builds as `clepsydra.fwsc` (a tagged release: `clepsydra-0.1.1.fwsc`). The host tests pass. It has **not
yet been installed on a physical FM‑1**.

## Build

CLEPSYDRA builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with
Pillow, the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh`
(macOS: through Docker). `sh tests/run_host.sh` runs CLEPSYDRA on your computer: the screens as PNG, the sound as WAV.
Every push to `main` builds the package on GitHub and leaves it on the `build` branch, named with its version
(`clepsydra-0.1.1.fwsc`).

## Credits

CLEPSYDRA is by [jaak-stjaaques](https://github.com/jaak-stjaaques), who asked for it and shaped it, and was written
with Claude (Anthropic).

It is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI,
mirror and backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work. The delay, the hall and the look of the pages come from
[LOOPHEADS](https://github.com/jaak-stjaaques/LOOPHEADS-public), [BUOY](https://github.com/jaak-stjaaques/BUOY) and
[PLUMB](https://github.com/jaak-stjaaques/Plumb). The screen font is [IBM Plex Mono](https://github.com/IBM/plex). The
logistic map and its period doubling are Robert May's and Mitchell Feigenbaum's; the dripping faucet is Robert Shaw's;
the water clock is Ctesibius'.

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices
and list the separately licensed assets.
