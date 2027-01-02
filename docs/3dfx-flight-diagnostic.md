# 3DFX flight diagnostic

This test build measures the reported bird turning in place. The normal
mission update, angle, speed, collision result, ground integration and
frame cap stay unchanged. No game assets or saves are needed to build it.

## Windows test

Use the 3DFX edition and enable `Log=1` under `[Debug]` in
`ScorchedPlanetFix.ini`. Run the test launcher normally at 60 FPS.
Start from the same save and watch a flying enemy for a few seconds
if it appears stuck. Exit the game and keep the new `ScorchedPlanetFix.log`.
A successful installation reports `bird_probe_installed`. Check the
session ID when repeating a test. To disable only this diagnostic on
the test branch, set `SCORCHED_BIRD_PROBE=0` before launch.

## What to check

The two known European 1.06 code layouts dispatch 24 worker slots and
12 soldier slots. Each group can contain several models. The shared
flight routine scales forward motion with elapsed time but requests
a fixed ten-degree yaw on certain obstacle contacts. Repeated contacts
could produce a very tight circle. The log needs to show whether the
same actor actually encounters these contacts while turning within a
small area. A turn in open space would require a different explanation.

This is a diagnostic branch. Keep it separate from release builds
pending an in-game trace.

## Trace interpretation

Only the collision query in the shared flight routine is observed. It
runs once with unchanged arguments and returns the original result.
The counter excludes actors outside the two pools. Some behaviors use
other movement paths, so zero calls in a window is useful information.
The query is never intercepted on Matrox or on an unrecognized layout.
The launcher can also enable logging automatically for its first run.

- `bird_begin`, `bird_summary` (every five seconds) and `bird_end` report
  cumulative counts. Level is the one-based campaign index only when
  the requested and loaded map agree. Zero means unknown. The group
  and zero-based slot identify a flyer within a window.
- `bird_window` reports a 1.2-second interval with a tight turn or
  repeated contact. Movement is sampled at most every 50 ms, including
  flyers that do not use the shared collision query. Slot, matrix or
  model changes and sampling gaps over 250 ms discard the interval.
- `tight` requires eight samples, a horizontal forward-vector dot
  product of at most -0.25 against the initial heading, and both
  horizontal excursion and altitude change within 0.30 game units.
  X and Z wrap at 64. `r2_1e6` is maximum squared horizontal excursion
  scaled by one million. `dy_1e3` and `min_dot_1e3` use thousandths.
- `turns` counts collision results that select the ten-degree branch,
  independent of the final heading. `peak` counts consecutive hits on
  one obstacle. `repeated` means peak >= 8 or turns >= 16. The summary
  counts intervals satisfying both criteria in `both`. These are signals
  for review. They do not prove the actor was on screen.
- Detailed events stop at 256 per mission. Summaries continue. The
  diagnostic stores no addresses in the log and modifies no save data.

Run the portable detector tests with `cc -std=c11 -O2 -Wall -Wextra -Werror tools/input/scorched_bird_probe_test.c -o bird-test && ./bird-test`.
The existing Windows x86 session fixture verifies that the collision
query is invoked once and its result is forwarded unchanged.
