# Frame rate option: 30 - 60 - 90 - 120 (the user, 2026-12-05)

Replaces the toggle "60 fps battles" by one setting, **"Frame rate target"** (a drop-down), with the values **30, 60, 90 and 120** (name chosen
by the user, 2026-12-05). **Global**: the target applies everywhere the port can make in-between pictures; where it cannot, the game's own rate stays.

**Scope for now (the user, 2026-12-05): fights and the open world of Dragon Adventure only.** The menus already run at 60; story scenes and
the rest below are left for later.

## Scope, in the order of work

1. Fights and the open world (the base: 30 -> 60 exists).
2. 90 and 120 there (two and three in-between pictures).
3. Story scenes drawn by the engine (the same kind of pictures as a fight's).
4. Menus (the game steps at 60 a second there; 120 needs one in-between picture; the delicate case: fades, rotations): last, tried with the lab's pictures.
- Films (the opening, the story's videos) are already-made pictures at 25 or 30 a second: no commands to blend, so they stay at their rate. Loading screens: no.
- A target that a zone cannot meet exactly is rounded to what it can (a menu has 60 or 120, not 90).

- **30**: as the game draws in battles and the open world (the original rate); no in-between pictures.
- **60**: one in-between picture between two of the game's 30 pictures a second (what "60 fps battles" does now).
- **90**: two in-between pictures between two game pictures (30 -> 90).
- **120**: three in-between pictures (30 -> 120).
- The game's own rate is not changed: its physics and fights step at 30 or 60 a second; only the pictures between steps are made. The
  controls answer at the game's pace as before.

## Notes for the work

- The in-between pictures are drawn from the game's commands by a second renderer (`gs/gpu/in_between_frames.h`), blended half way between
  two frames; for 90 and 120 the blend factor takes the values 1/3, 2/3 and 1/4, 2/4, 3/4. The main renderer's own picture and the
  presenter's timing (each picture shown at its time, VRR) follow the number of pictures per step.
- In the menus the game steps at 60 a second: 60 stays 60 there; 90 and 120 would need 1.5 or 2 pictures per step (120: one in-between;
  90 is not a whole multiple, so it would show unevenly: to be decided, probably 90 only where the step is 30).
- Cost: the GPU draws each in-between picture; the second renderer uses about 2 GB more video memory at the high internal resolutions; the
  port already lowers the internal resolution by itself when the pictures do not keep up (probe/entry_probe.cpp, "Degrade").
- Camera cuts, scene changes and effects that do not blend need care; the code that skips them now (cuts, unpaired lists) must work for
  several in-between pictures.
- Applies at once (the second renderer is started and stopped while playing, as the current toggle does).

## When (the user, 2026-12-05)

To be done **in one go on the next day**, not in steps: the drop-down "Frame rate target" with 30, 60, 90 and 120, for fights and the open
world. Order inside the work, each checked with the lab's pictures and counts (presented pictures a second, `presented_per_s` in the debug log):
1. The setting and its live switch (the toggle "60 fps battles" is replaced; "sixty_fps" in the settings file is read as 60 for old files).
2. The pictures per step (1, 2 or 3 in-between) and their blend factors; the presenter's timing for each picture.
3. The cuts and scene changes, the memory guard and the automatic fall of the internal resolution, for several in-between pictures.
4. The counter of frames and the debug log's lines.
