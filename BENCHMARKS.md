# Benchmarks: C and Blood

Measured on 2026-12-28 on an Apple M2 with 8 GB, macOS, a 1366×768 window and a 120 Hz display. C is `main` at `7608de5` (clang `-O2`), and Blood is `blood-rewrite` at `b26cc96` (Blood 0.0.25, its default release build).

Both games ran unmodified with the same scripted input, one at a time. With vsync off they simulated the same frames, and the last frame of each script was pixel-identical. The scripts turn around in the machine's room, walk in a tunnel, and dig about 21 blocks of soft rock.

## Vsync off

Median of 6 runs each, about 1,380 frames per run.

| | Room: C | Room: Blood | Walking: C | Walking: Blood | Digging: C | Digging: Blood |
| --- | --- | --- | --- | --- | --- | --- |
| Average FPS | 525 | 520 | 502 | 493 | 513 | 514 |
| Average frame time | 1.91 ms | 1.92 ms | 1.99 ms | 2.03 ms | 1.95 ms | 1.95 ms |
| 99th percentile frame time | 5.98 ms | 5.95 ms | 6.06 ms | 6.11 ms | 9.64 ms | 7.94 ms |
| 1% low FPS | 157 | 158 | 154 | 154 | 82 | 105 |
| Main-thread CPU per frame | 0.48 ms | 0.50 ms | 0.55 ms | 0.59 ms | 0.57 ms | 0.57 ms |

Median main-thread CPU time of a frame that breaks a block: 9.9 ms in C, 7.5 ms in Blood.

## Vsync on, 120 Hz

Median of 3 runs each, about 1,080 frames per run. These used real time, so the frames of the two games don't match exactly, and the window was in the background.

| | Room: C | Room: Blood | Walking: C | Walking: Blood | Digging: C | Digging: Blood |
| --- | --- | --- | --- | --- | --- | --- |
| Average FPS | 119.7 | 119.9 | 120.0 | 120.1 | 119.3 | 119.4 |
| Worst frame | 17.6 ms | 17.0 ms | 14.8 ms | 11.6 ms | 16.9 ms | 16.9 ms |

Median main-thread CPU time of a frame that breaks a block: 4.7 ms in C, 4.5 ms in Blood.

## Startup and memory

Startup times are the median of 18 launches each. Peak memory is from the vsync-off runs.

| | C | Blood |
| --- | --- | --- |
| Launch to first frame | 896 ms | 988 ms |
| World generation and light | 470 ms | 639 ms |
| Meshing and uploading all 64 chunks | 224 ms | 162 ms |
| Peak memory | 829 MB | 841 MB |

## Not measured

GPU time, real audio output, menus, larger windows and long sessions.
