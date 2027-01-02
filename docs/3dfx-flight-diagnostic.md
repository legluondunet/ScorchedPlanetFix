# 3DFX flight diagnostic

This 3DFX 1.06 test build uses the game's elapsed time for vehicle
steering in flight and obstacle turns. It also checks short ground
updates and repeated contact with the same obstacle. No game assets
or saves are needed to build it.

## Windows test

In `ScorchedPlanetFix.ini`, set `Log=1` under `[Debug]` and
`FPSLimit=60` under `[Graphics]`. The default and maximum are 60 FPS
regardless of VSync.

Drive up a slope, take off, hold a turn and test lateral movement.
Check for excessive steering delay or difficulty aiming.
Watch birds around obstacles on levels 1 and 2. Level 4 has wasps.
Exit normally and keep the new runtime log.

Look for `motion_trial_installed`, `ground_substeps_installed`,
`bird_probe_installed` and `bird_clearance_installed`. Check the session
ID when comparing logs. The test branch uses these environment switches
at launch. They do not change the INI.

| Setting | Effect |
| --- | --- |
| `SCORCHED_MOTION_TRIAL=0` | Restore the previous clearance build, including the eight-query threshold and the existing one-to-two ground fix. |
| `SCORCHED_BIRD_CLEARANCE=0` | Disable vertical correction. Combine with the previous switch for measurement only. |
| `SCORCHED_BIRD_PROBE=0` | Leave the shared flyer routine entirely untouched. Vehicle and other enemy corrections are independent. |

The motion and flight experiments require logging. The previous manual
world cadence experiment also disables the motion trial. The default
one-to-two ground fix works without logging.

## Motion trial

The native clock advances by 12 units per second. The reference for the
trial is the observed 30 FPS behaviour, or 0.4 units per frame. Above
that frequency, incremental angles are multiplied by elapsed units
divided by 0.4. Slower frames retain the original angle. Only verified
calls in ordinary missions are eligible. No world updates are dropped,
the clock stays unchanged and Matrox does not compile these changes.

- In flight the vehicle uses a filtered steering input. Only the
  incremental heading change is scaled. The pitch, bank, sideways
  movement and input filter keep the original code.
- A ten-degree obstacle turn becomes five degrees at 60 FPS. This applies
  to both flyer pools and the spider, mammoth, triceratops, scorpion and
  yeti movement routines. The shared flight routine also serves some
  civilians and guided projectiles. These callers only contribute counts.
- On the ground the original loop truncates elapsed units times 8.33333.
  A short positive frame can yield zero passes. The trial runs two
  substeps in that case, using the existing native time division and
  restoration. A zero elapsed time stays zero.

Cumulative `motion_summary` lines appear every five seconds. The final
`motion_end` line covers the mission. `ground_zero` counts recovered
ground steps. `yaw` counts nonzero vehicle steering calls and `degrees`
gives absolute applied/requested yaw in whole degrees. The species
fields and `flyers` count eligible obstacle turns. `scaled` counts changed
angles across these groups and the vehicle. `civilian_hits` and
`guided_hits` count positive queries in the two excluded pools.

## Controlled comparisons

These results come from running isolated routines of both game editions
with synthetic inputs. They do not establish full-level behaviour.

| Test | 30 Hz reference | 60 Hz native | 60 Hz trial |
| --- | ---: | ---: | ---: |
| Vehicle heading after one second from neutral at full steering | 83.86° | 165.87° | 82.93° |
| Vehicle heading over one second with settled full steering | 120° | 240° | 120° |
| Mean absolute contact-duration error in 15 ground enemy approaches | 0 ms | 422 ms | 13 ms |

The approaches cover five species and three box widths on flat ground.
An earlier synthetic 120 Hz run reduced the mean error from 599 to 15 ms,
but scorpions and yetis could still leave the obstacle on a different
heading. That rate is outside the supported range of 1 to 60 FPS.

Straight shot travel, ballistic flight, civilian motion and falling
bonuses are unchanged. A separate test found that one
explosion variant increases its collision radius per update. Altering it
could affect damage, so this movement trial leaves it alone.

## Clearance trial

The original contact response puts the bird's origin 0.075 units above
the obstacle. The collision check uses a sphere of radius 0.10 around a
local centre transformed by the bird's matrix. The sphere can still
intersect the obstacle after the turn and trigger another turn on the
next update.

On levels 1 and 2 the trial waits for 1.6 engine ticks (about 133 ms)
of consecutive contact from the same slot with the same obstacle of
type `0x80`. Each update contributes at most 0.4 ticks. It only
accepts active model 0 workers and soldiers with the verified radius.
After the original rotation, it raises the bird just enough to put the
bottom of the sphere 0.005 units above the top. It rejects unexpected
poses and adjustments larger than 0.075. Other levels, including the
wasps on level 4, receive no vertical correction.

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

The collision query in the shared flight routine
runs once with unchanged arguments and returns the original result.
The bird counter excludes actors outside the two flyer pools. Some behaviors use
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
timed contact, matrix ownership, model filtering and the level gate.
