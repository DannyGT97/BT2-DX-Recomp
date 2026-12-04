# BT2 DX - Recomp

Fork of [BT2 Recomp](https://github.com/oric212/BT2-Recomp) by **oric212**, who did all of the recompilation, runtime and tooling work. Full credit goes to the original author; this fork keeps the GPL-3.0 license (see `LICENSE`).

## What this fork changes

The original only accepts the retail USA disc (SLUS-21441): it checks the size and a FNV-1a hash of `SLUS_214.41`. The DX mod keeps the same executable size but has a different hash, so the original rejects it.
This fork changes that expected hash (`runtime/ee/guest_image.cpp`) to the one of the DX disc:

| | size | FNV-1a 64 |
|---|---|---|
| Retail USA | 2675936 | `0xC352CFE3D195477E` |
| DX V1.04 | 2675936 | `0x1038486799C6F54A` |

## Quick use (no compiling)

1. Download and unzip the official [BT2 Recomp v0.2](https://github.com/oric212/BT2-Recomp/releases/tag/v0.2).
2. Download `tools/dx/patch-dx.ps1` from this repo into that folder.
3. In that folder run: `powershell -ExecutionPolicy Bypass -File patch-dx.ps1`
4. Put your DX V1.04 `.iso` in `data` and start `bt2-launcher.exe`.

The script only swaps the 8-byte expected hash in `bt2-entry-probe.exe` and saves a `.bak` backup.

## The disc

Required image: **Dragon Ball Z Budokai Tenkaichi 2 DX V1.04** (`Dragon Ball Z Budokai Tenkaichi 2 DX V1.04.iso`, 3363110912 bytes).
It is **not included** and not distributed here. Find it yourself, and put it in the `data` folder. The `.iso` and `data/` are git-ignored.

## Limitations

The game code is recompiled from the retail executable. Any code changes the DX mod makes inside `SLUS_214.41` are not reflected (data-file changes load normally). Not fully tested; report problems with `user/last-run.log`.

Build instructions are the same as the original project's README.
