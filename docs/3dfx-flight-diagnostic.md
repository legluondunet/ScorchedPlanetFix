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
