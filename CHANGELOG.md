# Changelog

## 0.1.1

- The key lights: each tap's four keys fade from left to right (STEADY brightest, CHAOS faintest), so every tap is
  easy to find with everything muted. A muted tap's key goes dark; the tap's key lights up at every drop.
  (Two fainter LED steps in the FM-1's key scan, `fm1_input.h`.)

## 0.1

The first CLEPSYDRA: six dripping taps, each a drum.

- The taps drip by the logistic map (the dripping faucet): FLOW takes a tap from STEADY to SWING (50 .. 66 %), FOUR,
  EIGHT and CHAOS, with windows of THREE, FIVE, SIX. Each tap keeps its PULSE on average; GRID snaps it, OFFSET moves
  it, SIZE makes the drops that waited longer louder.
- The FIG TREE on the SEQ page: the bifurcation diagram, where the tap drips on it, its last drops.
- Eleven synthesised drums: KICK, SNARE, CLAP, HAT, TOM, WOOD, BELL, SHAKER, DROP, ZAP, STATIC.
- REC freezes the last LOOP bars (1 .. 16) and plays them again and again; REC again thaws them.
- SEL shakes a tap (a new pattern; hold: all six). OCT- / OCT+ move it a grid step.
- The keys: four for each tap (STEADY, SWING, FOUR, CHAOS; the lit one again mutes it), FLOOD, STILL and HUSH held.
- SPRAY (ARP): drops splash into rolls. The VALVE (ENV): a build-up over bars. The TIDE (LFO): a slow sine in bars.
- ECHO and ROOM sends for each tap, DRIVE; 8 kits and 8 USER slots.
- Dinghy inside: MIDI clock sync, MIDI out (every drop, General MIDI drum notes) and in, USB audio, FM-1 Mirror, the
  backup page.
