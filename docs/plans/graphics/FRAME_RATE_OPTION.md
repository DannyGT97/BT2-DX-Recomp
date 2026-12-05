# Frame rate option: 30 - 60 - 90 - 120 (the user, 2026-12-05)

Replaces the toggle "60 fps battles" by one setting, **"Frame rate"** (a drop-down), with the values **30, 60, 90 and 120**. (Name chosen with
the user; the other candidates: "Smooth motion", "Frame rate target".)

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
