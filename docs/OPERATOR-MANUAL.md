# CLEPSYDRA operator manual

CLEPSYDRA 0.1.1 for the M‑VAVE FM‑1. Six dripping taps, eleven drums, percussion only.

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen: a clay water clock; its drops fall as one stream, fork into two, four, then scatter, and the version"></p>

A tap that drips slowly drips **steadily**: tick, tick, tick. Open it a little more and something strange happens: the
drops start to come **in pairs**, a long wait and a short one. More, and the pairs split into **fours**, then
**eights**, then the dripping turns to **chaos**, which never repeats, yet has windows of order inside it (a
**three**). Physicists found this in real kitchen taps in the 1980s; it is the logistic map, `x' = r x (1 - x)`.

CLEPSYDRA has **six such taps**, and every tap is a **drum**. Each drop plays it. The wait before the next drop comes
from the map, so turning a tap's **FLOW** moves its drum through

**STEADY** (straight time) → **SWING** (long-short, 50 % to 66 %) → **FOUR** → **EIGHT** → **CHAOS** (with **THREE**,
FIVE, SIX inside).

Two things keep it musical:

- **A tap keeps its PULSE.** However wildly it drips, its drops average its PULSE (a 1/8 hat in chaos still plays eight
  drops a bar, on average), so every tap stays with the bar. In SWING and FOUR the pattern even fits the bar exactly.
- **A drop that waited longer is bigger.** SIZE makes the short drops quieter, so the accents come from the water too.

You do not program steps. You choose how each tap drips and what it sounds like, then you **play the water**: with
the keys, with FLOW, with SHAKE, and when you hear something you love, **REC freezes it**.

Two colours carry the idea on the screen: **water blue** is time (the dripping), **clay** is the drums (the sound). A
clepsydra, the Greek water clock, was a clay pot.

## On every page

```
HOME  1 KICK               [battery]     the page, and the selected tap (its number and its drum)
BAR 2/2  ▬▬▬▬ ▬▬━━━━  FLOWING            the loop line: the bar of the LOOP, FLOWING or FROZEN
[ the picture ]
1 FLOW          20 SWING 62%             the four knobs, KNOB 1..4
2 PULSE                  1/8
3 LEVEL                  58%
4 PAN                   R 24
SEL: SHAKE   REC: FREEZE                 what a button does here, or what just happened
```

The loop line says **ICE** and **FROZEN** while REC holds a loop, **FREEZING** or **THAWING** until the next bar line,
**STOPPED** when the transport is stopped.

CLEPSYDRA is silent at power-on: the taps open when you press **PLAY**.

## The panel

| Control | What it does |
| --- | --- |
| **PLAY/STOP** | PLAY opens the taps: every tap starts from its seed on the downbeat. STOP shuts them. A MIDI clock's START does the same, on the DAW's downbeat |
| **REC** | **Freezes** the water at the next bar line: the last LOOP bars you heard come back again and again, exactly. REC again: it **thaws** and flows on from there. **Hold REC**: thaw, and every tap starts again from its seed |
| **SEL** | **Shakes** the selected tap: a new pattern, the same FLOW (frozen: a new frozen pattern). **Hold SEL**: all six |
| **OCT− / OCT+** | Moves the selected tap one GRID step earlier or later (FREE: 1/32). The same as OFFSET |
| **HOME, SEQ, EDIT, ARP, ENV, LFO, FX, GLO** | Their page. Pressed again on their own page: **ARP** turns SPRAY on or off, **ENV** opens or shuts the VALVE, **LFO** turns the TIDE on or off |
| **EDIT** held on the EDIT page | A new drum for the selected tap (a random drum and sound) |
| **SAVE** | Saves the whole kit into the USER slot you are on, or the last one you used |
| **SELECT** (encoder) | Selects a tap, 1 to 6 |
| **ALGORITHM** (encoder) | The selected tap's drum: KICK, SNARE, CLAP, HAT, TOM, WOOD, BELL, SHAKER, DROP, ZAP, STATIC |
| **PRESETS** (encoder) | The 8 kits and the 8 USER slots |
| **KNOB 1..4** | The four rows of the page |
| **MASTER** | The volume |

While the transport is stopped, turning ALGORITHM or an EDIT knob plays the drum, so you can hear what you change.

## The keys: play the water

The 27 keys are **four for each tap**, from the left, then three held moves:

```
 tap 1      tap 2      tap 3      tap 4      tap 5      tap 6       held
F3 .. G#3  A3 .. C4   C#4 .. E4  F4 .. G#4  A4 .. C5   C#5 .. E5   F5     F#5    G5
S  W  4  C  S  W  4  C  ...                                         FLOOD  STILL  HUSH
```

| Key | |
| --- | --- |
| **S** STEADY | FLOW 2: straight time |
| **W** SWING | FLOW 20: long-short, about 62 % |
| **4** FOUR | FLOW 42: a four-drop groove |
| **C** CHAOS | FLOW 67: never the same |
| the **lit** key again | **Mutes** the tap (all four keys go dark). Again: it is back |
| **F5 FLOOD** (hold) | Every tap floods into chaos: a fill. Let go: back |
| **F#5 STILL** (hold) | Every tap drips STEADY: everything straight, for a moment |
| **G5 HUSH** (hold) | Only the selected tap is heard |

**The lights.** Each tap's four keys fade from left to right: STEADY the brightest, then SWING, FOUR, and CHAOS the
faintest. So the start of every tap is easy to find, even with everything muted: it is the bright key after the
faint one.

- The key the tap is set to **lights up at every drop** (stopped: it stays lit), so the keybed shows the whole rhythm.
- A **muted** tap's key goes **dark**: you still see where it was. Press it to bring the tap back; press another of its
  keys and it comes back in that regime (the dark key fades back in).
- FLOOD, STILL and HUSH glow, and light up while you hold them.

Pressing a tap's key also selects it. The keys set FLOW to those four places; KNOB 1 on HOME or SEQ goes anywhere in between.

## HOME: the taps

<p align="center"><img src="screenshots/home.png" width="320" alt="HOME: six taps on a pipe, KICK CLAP HAT SHKR DROP WOOD, drops falling, the WOOD tap muted, the KICK tap framed; the knobs FLOW, PULSE, LEVEL, PAN"></p>

The six taps on their pipe. A drop falls from a tap each time it drips and rings out on its pool; a muted tap is
crossed out. The selected tap is framed.

| Knob | | |
| --- | --- | --- |
| 1 | **FLOW** | 0 to 100, and what it does there: STEADY, SWING with its swing (53 % to 66 %), FOUR, EIGHT, SIXTEEN, CHAOS, THREE, FIVE, SIX, TWELVE |
| 2 | **PULSE** | The tap's average drop: 1/32, 1/16 T, 1/16, 1/8 T, 1/8, 1/4 T, 1/4, 1/2 T, 1/2, 1 BAR, 2 BARS |
| 3 | **LEVEL** | How loud the tap is |
| 4 | **PAN** | Left to right |

## SEQ: the fig tree

<p align="center"><img src="screenshots/seq.png" width="320" alt="SEQ: the bifurcation diagram, one branch splitting into two, four, then chaos, a clay line at the tap's FLOW and dots at its last drops; the knobs FLOW, GRID, OFFSET, SIZE"></p>

The picture is the **fig tree**, the logistic map's bifurcation diagram: left to right is FLOW, up and down is where
the drops can fall on their orbit (high: a long wait). One line is STEADY, it forks into two (SWING), four, eight, then
the grey cloud of CHAOS, with clear stripes (THREE, FIVE ...) in it. The **clay line** is where the tap drips now (with
the TIDE and the VALVE; the dotted line is its own FLOW), the **dots** are its last drops. The four ticks at the
bottom are where the keys put it.

| Knob | | |
| --- | --- | --- |
| 1 | **FLOW** | As on HOME |
| 2 | **GRID** | FREE (the drops fall where the water says: real swing, real chaos), or snapped to the nearest 1/32, 1/16 T, 1/16, 1/8 T, 1/8, 1/4. Two drops on one grid line play once |
| 3 | **OFFSET** | Where the tap's first drop falls in the bar: ON THE ONE, +1/32 ... +31/32. It moves at once, frozen or not (OCT− / OCT+ too) |
| 4 | **SIZE** | 0 %: every drop as loud. Up: the drops that came sooner than PULSE are smaller, so the long ones are the accents |

The footer says what the tap is doing **now**.

## EDIT: the drum

<p align="center"><img src="screenshots/edit.png" width="320" alt="EDIT: a kick struck alone, its loudness dying away, a dotted mark at its DECAY; the knobs TUNE, DECAY, SWEEP, CLICK"></p>

**ALGORITHM** picks the drum. The picture is the drum struck alone: its loudness over a little more than its DECAY
(the dotted mark: 60 dB down). **Hold EDIT** on this page for a new random drum.

| Knob | | |
| --- | --- | --- |
| 1 | **TUNE** | Its pitch, in Hz (HAT: a factor of the TR-808's six metal oscillators, 0.50 X to 2.00 X) |
| 2 | **DECAY** | How long it rings: 6 ms to 4 s |
| 3 | its own | See below |
| 4 | its own | See below |

| Drum | | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- |
| **KICK** | a sine falling from up to 9x its pitch | **SWEEP** how far it falls | **CLICK** the beater |
| **SNARE** | two sines (the shell) and noise (the wires) | **BRIGHT** the wires' tone | **SNAPPY** wires against shell |
| **CLAP** | band-passed noise in three quick claps, then a tail | **RING** the band's resonance | **SPREAD** the gap between the claps |
| **HAT** | six square waves at a TR-808's ratios, and noise, high-passed | **BRIGHT** | **NOISE** metal against noise |
| **TOM** | a sine with a gentler fall | **SWEEP** | **SKIN** a little dark noise |
| **WOOD** | a struck block: two partials | **HOLLOW** the upper partial | **CLICK** |
| **BELL** | the TR-808 cowbell: two squares | **BODY** its low-pass | **RING** the second square |
| **SHAKER** | grains of noise, high-passed (TUNE: where) | **GRAIN** coarser grains | **ATTACK** a softer start |
| **DROP** | a water drop: a bubble's sine that rises as it rings | **RISE** how far | **SPLASH** a little noise |
| **ZAP** | a sine that falls a long way, fast | **SWEEP** | **SPEED** |
| **STATIC** | noise held at the rate TUNE, crushed | **CRUSH** fewer bits | **CRACKLE** more gaps |

## ARP: SPRAY

<p align="center"><img src="screenshots/arp.png" width="320" alt="SPRAY: a clay drop and the blue droplets after it, getting smaller; the knobs CHANCE, DROPLETS, GAP, FADE"></p>

A drop may **splash into droplets**: rolls, ratchets, flams. The picture shows a drop (clay) and its droplets (blue).
**ARP** pressed on this page turns SPRAY on or off for every tap (it glows while on).

| Knob | | |
| --- | --- | --- |
| 1 | **CHANCE** | How many of the selected tap's drops splash, 0 % (never) to 100 % |
| 2 | **DROPLETS** | 2, 3, 4, 6 or 8, the drop included |
| 3 | **GAP** | Between them: 1/64, 1/32 T, 1/32, 1/16 T, 1/16 |
| 4 | **FADE** | How much smaller each droplet is |

## ENV: the VALVE

<p align="center"><img src="screenshots/env.png" width="320" alt="VALVE: the curve over the bars, rising for 8 bars then snapping shut, a dot where it is now; the knobs RISE, FALL, DEPTH, MODE"></p>

A **build-up**. The valve opens every tap's FLOW a little more, bar after bar, then snaps shut: the straight beat turns
into swing, fours, chaos, and lands back on the one. **ENV** pressed on this page opens it (on the next bar line) or
shuts it. ENV blinks while it is open.

| Knob | | |
| --- | --- | --- |
| 1 | **RISE** | How many bars it takes to open: 1 to 32 |
| 2 | **FALL** | SNAP SHUT, or how many bars it takes to close: 1 to 32 |
| 3 | **DEPTH** | How much FLOW it adds at the top, 0 to 100 |
| 4 | **MODE** | **ONCE**: it rises, then falls by itself. **HOLD**: it rises and stays open until you press ENV again |

## LFO: the TIDE

<p align="center"><img src="screenshots/lfo.png" width="320" alt="TIDE: one cycle of a slow sine and the taps on it as dots; the knobs TARGET, TAPS, RATE, DEPTH"></p>

A slow sine, counted in bars, that moves one thing of the taps. The dots are the taps on it. **LFO** pressed on this
page turns the tide on or off (it glows while on).

| Knob | | |
| --- | --- | --- |
| 1 | **TARGET** | **FLOW** (the rhythm breathes: up to ±50), TUNE, DECAY, TONE (KNOB 3 of EDIT), LEVEL, PAN |
| 2 | **TAPS** | **ALL TAPS**, **ALL, A WAVE** (each a sixth of a cycle after the one before: it rolls across the pipe), or one tap |
| 3 | **RATE** | One cycle in 1/2 BAR ... 64 BARS |
| 4 | **DEPTH** | How much |

TUNE, DECAY, TONE, LEVEL and PAN are taken at each drop, so every drop sounds a little different as the tide moves.

## FX

<p align="center"><img src="screenshots/fx.png" width="320" alt="FX: a drop, its echoes and the room after it; the knobs ECHO, ROOM, TIME, DRIVE"></p>

An **ECHO** and a **ROOM**, in parallel, each fed by every tap's own send: a snare can be in a big room while the kick
stays dry. They are LOOPHEADS' 12-bit effects, a little grainy, like the old samplers.

| Knob | | |
| --- | --- | --- |
| 1 | **ECHO** | The selected tap's send to the echo |
| 2 | **ROOM** | The selected tap's send to the room |
| 3 | **TIME** | The echo, in time with the tempo: 1/32 ... 1/4 D |
| 4 | **DRIVE** | The whole mix into a soft clip, up to 8x: from warm to crushed |

## GLO

<p align="center"><img src="screenshots/glo.png" width="320" alt="GLO: the tempo, the loop's bars as boxes with the current one lit; the knobs TEMPO, LOOP, SYNC, MIDI CH"></p>

| Knob | | |
| --- | --- | --- |
| 1 | **TEMPO** | 40 to 240 BPM (MIDI when a clock leads) |
| 2 | **LOOP** | How many bars REC freezes: 1, 2, 4, 8 or 16 |
| 3 | **SYNC** | AUTO (a MIDI clock that comes in leads) or INTERNAL |
| 4 | **MIDI CH** | OMNI or 1 to 16, in and out |

## REC: the ice

Every tap is remembered at each bar line, for the last 16 bars. **REC** freezes at the next bar line: from then on the
last **LOOP** bars (GLO) come back again and again, exactly as they were, the TIDE's place in its cycle too. The loop
line turns ice white.

While it is frozen you can still turn things: change a tap's FLOW and the frozen drops take the new flow, from the same
seeds, every time round (a new pattern that also repeats). SHAKE gives a tap a new frozen pattern. OFFSET moves it.
Change a drum, a level, an effect: the rhythm stays.

**REC** again thaws it at the next bar line, and the water flows on from where the ice was. **Hold REC** thaws it and
starts every tap from its seed.

## The kits

| | |
| --- | --- |
| **FIRST DROP** | Four on the floor, a clap, a swinging hat, a shaker in fours, a chaotic drop; the wood is muted |
| **WATER CLOCK** | Everything STEADY: the place to start turning FLOW |
| **MONSOON** | A broken beat in chaos, with snare and hat rolls; the tide rolls the flow across the taps |
| **LEAKY ROOF** | Water drops and wood in the echo, slow and wet |
| **CISTERN** | Dub: a deep kick, a swinging wood in the echo, a chaotic tom |
| **BROKEN TAP** | Zaps, static and storms, on a 1/32 grid |
| **RAIN STICK** | Shakers and hats in sprays, panned by the tide |
| **SIX DRIPS** | One tap in each regime: STEADY, SWING, FOUR, EIGHT, THREE (three against four) and CHAOS |

PRESETS loads a kit (also by MIDI program change). **SAVE** keeps the whole kit in a USER slot.

## MIDI

- **Out**: every drop, a note on the MIDI channel (OMNI: channel 1), velocity from its SIZE: KICK 36, SNARE 38,
  CLAP 39, HAT 42, TOM 45, WOOD 76, BELL 56, SHAKER 70, DROP 77, ZAP 81, STATIC 54 (General MIDI drums).
- **In**: the same notes play the tap with that drum, by hand; C4 to F4 play taps 1 to 6 whatever their drums. A
  program change loads a kit. A clock leads the tempo (SYNC AUTO), START opens the taps on the downbeat, STOP shuts them.
- Over USB, and on the FM‑1's TRS MIDI IN jack.

## Safety

CLEPSYDRA has only been tested on a computer (`tests/run_host.sh`). Keep a firmware you trust ready to flash back. If
it ever crashes during start-up twice, the FM‑1 starts in the USB rescue by itself; you can force it by holding
**OCT−** while you switch on.
