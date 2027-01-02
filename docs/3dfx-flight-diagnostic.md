# 3DFX flight diagnostic

This test build measures tight turns and tries a small vertical correction
after repeated contact with the same obstacle. The flight trial preserves
the native turn angle, speed, collision result, ground integration and
frame cap. No game assets or saves are needed to build it.

## Windows test

Use the 3DFX edition and enable `Log=1` under `[Debug]` in
`ScorchedPlanetFix.ini`. Run the test launcher normally at 60 FPS.
Start from the same save and watch a flying enemy for a few seconds
if it appears stuck. Exit the game and keep the new `ScorchedPlanetFix.log`.
A successful installation reports `bird_probe_installed` and
`bird_clearance_installed`. Check the session ID when repeating a test.
For a measurement-only comparison, set `SCORCHED_BIRD_CLEARANCE=0` before
launch. Setting `SCORCHED_BIRD_PROBE=0` disables both. Both features
require logging in this test build.

## Clearance trial

The original contact response puts the bird's origin 0.075 units above
the obstacle. The collision check uses a sphere of radius 0.10 around a
local centre transformed by the bird's matrix. The sphere can still
intersect the obstacle after the turn and trigger another turn on the
next update.

On levels 1 and 2, the trial waits for eight consecutive queries from the
same slot to hit the same obstacle with flags exactly `0x80`. It only
accepts active model 0 workers and soldiers with the verified radius.
After the original rotation, it raises the bird just enough to put the
bottom of the sphere 0.005 units above the top. It rejects unexpected
poses and adjustments larger than 0.075. Other levels, including the
wasps on level 4, retain the original flight behaviour.

Watch for a prolonged pivot, a vertical jump or a repeated bounce near
an obstacle. The log does not show whether an actor was visible or which
wing poses were drawn. A short 60 fps recording helps check any doubled
wings frame by frame.

## What to check

The two known European 1.06 code layouts dispatch 24 worker slots and
12 soldier slots. Each group can contain several models. The shared
flight routine scales forward motion with elapsed time but requests
a fixed ten-degree yaw on certain obstacle contacts. Compare contact
streaks and tight turns against a measurement-only run. A turn in open
space would require a different explanation.

Keep this trial separate from release builds pending in-game validation.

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
- `longest80` counts the longest uninterrupted series of contacts
  with one `0x80` obstacle across reporting windows. `attempts` counts
  the checks after rotation and `lifts` counts accepted corrections.
  `max_lift_1e3` is the maximum adjustment in thousandths of a unit.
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
The Windows x86 session fixture checks query and rotation forwarding,
the eighth contact, matrix ownership, model filtering and the level gate.
