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

# OpenGL and Metal

Measured on 2026-12-31 on the same machine and window, in one session, the two apps in turns: three batches of OpenGL (`60871b6`) and two of Metal (`c1504e6`), both Blood 0.0.26. Another script than above, so the figures don't compare with those: 460 frames each of turning around in the machine's room, moving down a tunnel, and digging 23 blocks beside it, without sound or specters. Each value is the median of the runs, with the least and the most.

The pictures are nearly the same. A pixel counts as different if a colour channel is off by more than 2 of 255. The script's pictures differ in at most 0.03% of their pixels. Of the 54 captures of `tools/captures.sh`, 53 stay within the 0.1% that `tools/captures_diff.py` allows. `machine_close` doesn't: it has 0.13%, in one-pixel lines along edges that run exactly through pixel centres.

A frame counts from the end of one wait for the display to the end of the next. OpenGL waits at the end of a frame, when it hands the picture over. Metal waits at the start, for the next picture, so that the input is read as late as possible.

## Vsync on, 120 Hz

What a player gets. 9 runs of OpenGL, 6 of Metal, started with `open` and in front.

| | OpenGL | Metal |
| --- | --- | --- |
| Room: average | 8.42 ms (8.40 to 8.46) | 8.35 ms (8.34 to 8.36) |
| Room: 99th percentile | 11.99 ms (10.37 to 16.45) | 12.28 ms (11.29 to 14.18) |
| Moving: average | 8.33 ms (8.33 to 8.37) | 8.33 ms (8.33 to 8.33) |
| Moving: 99th percentile | 10.21 ms (9.37 to 10.47) | 8.81 ms (8.75 to 8.85) |
| Digging: average | 8.51 ms (8.48 to 8.55) | 8.41 ms (8.37 to 8.46) |
| Digging: 99th percentile | 16.80 ms (16.60 to 16.98) | 13.06 ms (12.26 to 13.59) |
| Main-thread CPU per frame: room | 1.34 ms (1.27 to 1.40) | 0.72 ms (0.69 to 0.74) |
| Main-thread CPU per frame: digging | 1.58 ms (1.51 to 1.64) | 1.08 ms (1.03 to 1.09) |
| Main-thread CPU of a frame that breaks a block | 7.45 ms (7.18 to 7.64) | 7.83 ms (7.53 to 7.93) |
| Time of a frame that breaks a block | 8.41 ms (8.31 to 15.06) | 8.33 ms (8.10 to 8.52) |
| Of the 23 blocks, those with a frame over 12.5 ms, from the one that breaks it to the fourth after | 10 (8 to 12) | 6 (3 to 8) |

**Worse on Metal:** a frame that breaks a block takes 0.4 ms more of the main thread, beyond the spread. Meshing and sending the chunk take equally long in both. The rest is mostly the light's rules, which are the same code. It probably runs slower because the processor rests longer between Metal's shorter frames, but that wasn't proven.

The first block of a run is worse too: 14.6 ms of the main thread (14.2 to 15.6), against 13.2 ms (12.0 to 14.5) on OpenGL. It lies at a chunk's edge, so two chunks are sent in one frame. The second needs another upload buffer, whose memory is new, and first writing 9 MB of new memory takes about 3 ms. Later blocks use both buffers again.

The room's 99th percentile is set by the first half second after launch. After that, it is 8.8 ms on Metal and 10.5 ms on OpenGL.

## Vsync off

These figures don't compare the renderers. With vsync off, macOS gives Metal a new picture only every 6 to 7 ms, and the game waits for it. OpenGL isn't held back like that.

| | OpenGL | Metal |
| --- | --- | --- |
| Average: room, moving, digging | 1.47, 1.46, 1.18 ms | 6.33, 6.89, 6.61 ms |
| 99th percentile: room, moving, digging | 5.07, 4.71, 3.73 ms | 14.05, 13.33, 15.61 ms |
| Main-thread CPU of a frame that breaks a block | 1.85 ms | 7.30 ms |

Metal without the display, each frame drawn into a texture and waited for until the GPU is done, takes 1.68, 1.66 and 1.44 ms on average, and a frame that breaks a block 1.39 ms of CPU (3 runs). The averages include waiting for the GPU and leave out handing the picture to the display, so they can't be compared with OpenGL's directly.

## Startup and memory

12 launches of Metal and 18 of OpenGL. Memory is the footprint that macOS counts, which includes the GPU's.

| | OpenGL | Metal |
| --- | --- | --- |
| Launch to first frame | 1013 ms (992 to 1041) | 1001 ms (983 to 1009) |
| Memory in play, before the first dig | 827 MB | 819 MB |
| Peak memory of the script | 827 MB (827 to 828) | 848 MB (847 to 848) |
| Memory after each of five new games in one run | 902 MB each time | 812 to 815 MB |
| Peak memory of the five new games | 911 MB | 877 MB |

**Worse on Metal:** the script's peak is 21 MB higher. It is reached while digging. Two upload buffers of 10.5 MB are kept, because making a new one for each dig took 3 ms, and the changed chunk's old and new mesh (9 MB each) exist together for a moment.

## Not measured

GPU time, specters, sound, menus, the drill's beam, the darkness effect at work, larger windows and long sessions.
