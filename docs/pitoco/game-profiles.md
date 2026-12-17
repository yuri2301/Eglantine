# Pitoco game profiles: Switch 2 cost vs. this PC

This note covers the three Switch 2 games tested on the rig Pitoco is built for: Mario Kart World, Ocarina of Time and Donkey Kong Bananza. For each game it records how the game drives the hardware and what each part costs on a Switch 2. It then shows what the same work costs in Pitoco on this PC, and what Pitoco changes in code to fit it.

The numbers come from Pitoco's own profiler: "Log performance and memory every 10 seconds", which logs `Report:` and `ReportMethods` lines. The sessions are the user's v0.4.9 sessions of December 15–16, 2026:

- Mario Kart World: 85 minutes of races.
- Ocarina of Time: Hyrule Field and Death Mountain.

Bananza has no session this month.

## The two machines

| | Switch 2 (T239) | This PC |
| --- | --- | --- |
| CPU | 8× Cortex-A78C, 6 for games, 998 MHz docked | i5-10400F, 6 cores / 12 threads, 2.9–4.3 GHz |
| GPU | Ampere, 1536 CUDA cores, 1007 MHz docked (~3 TFLOPS) | RTX 3060, 3584 CUDA cores (~12.7 TFLOPS) |
| Memory | 12 GB LPDDR5X (9 GB for games), 102 GB/s docked | 16 GB DDR4 + 12 GB GDDR6 (360 GB/s) |
| GPU command processing | Done by the GPU's own front end: pushbuffer reading, macros (MME) and method decoding. It costs the CPU nothing. | Done in software by Pitoco's GPU threads: front (reads commands, runs macros) and back (methods, draw setup). The Vulkan worker records the Vulkan calls. Together they take about 2.2 CPU cores. |

The last row is the whole story on this rig:

- **GPU:** the 3060 has about 4× the T239's shader throughput. It ran at 45–57% busy in every session, so it is not the limit.
- **Game code:** the CPU runs the game's own code through Dynarmic, the ARM-to-x86 JIT, at roughly native A78C speed per core. It shares the six physical cores with work the Switch 2 does in GPU hardware for free.
- **The limit:** every frame waits for the GPU back thread.

## Mario Kart World (0400C3F00006E000)

What the game does per frame, at the logged 24 fps:

- **Draws:** ~1,650 real draws and ~4,200 draw ends (3D method 0x585 runs 101,000 times a second against 40,000 rasterizer draws). Many draws come from lists the game builds on the GPU, after culling, with zero or merged counts.
- **Register writes:** ~216,000 3D register writes reach the front; 56% of them write the value already there. About 37,000 reach the back. There are 17,500 constant-buffer data writes (0x8E4).
- **GPU-built command lists:** about 190 a frame. The front must wait for the back to finish writing each one before reading it (`writers of GPU-built lists`, 235 ms/s). It also waits for 16 macro DMA reads a frame (222 ms/s).
- **Compute:** ~110 dispatches, ~20 µs each on the back (compute class 0x107, inline QMD).
- **Textures:** ASTC textures are decoded on the GPU as the course streams, 100–300 a second.
- **Game code:** six cores, each ~57% in game code and ~14% in kernel and services. Five job threads run evenly at 360–440 ms/s each, so no single game thread is the limit.
- **Memory:** guest memory is ~9.7 of 9.8 GB in use; host RAM is 85–87% used, and free RAM dropped to 300–550 MB.

Cost on this PC (per second, averaged over 400 reports):

| Stage | Busy | Waiting | Per 42 ms frame |
| --- | --- | --- | --- |
| GPU back thread | 808 ms | 192 ms for the front | ~34 ms |
| GPU front thread | 614 ms | 264 ms for the back, 122 ms for the game | ~26 ms |
| Game (per core) | 711 ms | 289 ms | |
| Present fence wait | | 0 ms | runs a frame ahead |

Biggest back zones (ms/s):

- Register methods and their effects: 236
- Bind stage buffers: 81
- Fill image views: 57
- Other: 54
- Update buffers: 53
- Flush work: 44
- Compute: 39

**Limit:** the back thread. 60 fps needs it under ~16 ms a frame, about 2.1× faster.

## Ocarina of Time (0400486024DEC000)

What the game does:

- **Frame step:** a fixed 1/60 s step that never reads the clock. Pitoco patches it to follow real frame time (`nx2_oot_time.h`), so below 60 fps the game is slower to render but not in slow motion.
- **Foliage:** grass and leaves come from compute-built lists (dispatches 4–15), read through storage buffers. If the next frame overwrites that data while the GPU thread still reads it, the foliage flashes white for one frame. Frame overlap copies (`nx2_frame_hazard.h`) protect it, and v0.4.9 runs Ocarina a frame ahead by default.
- **Draws:** in Hyrule Field, 20,600 draws a second and 178,000 draw ends. 3.4 million 3D register writes reach the front (52% same value).
- **Storage bindings:** they average 12 MB, so binding stage buffers costs 3.1 µs per bind (140 ms/s), three times Mario Kart World's cost.
- **Front waits:** 273 ms/s for GPU-built lists, 270 ms/s for 4,200 macro DMA reads, and 115 ms/s for semaphores.

Cost on this PC (Hyrule Field, December 15):

| | v0.4.8 and earlier (Dec 9) | v0.4.9 (Dec 15) |
| --- | --- | --- |
| Frame | ~63 ms | 34–44 ms |
| Present fence wait | ~58 ms | ~1.5 ms |
| GPU back thread busy | 766 ms/s | 828 ms/s |

The back thread is again the limit: ~32 ms of work per frame.

Open rendering issue: "trees" at the horizon look wrong. It is not the Forest Temple fern that upstream fixed in `d171807c40`, which is a black fern inside the temple. It needs a screenshot to place.

## Donkey Kong Bananza (040074A01BF12000)

- Development has been on hold since November 5, and there is no profile this month.
- Pitoco waits for each Bananza frame (`frames_ahead` 0). Running ahead rewrote data the GPU thread was still reading, which caused freezes, crashes and rubber-banding.
- It shares the same paths as the other two games: split GPU threads, the same back-thread costs, and heavy compute (voxel destruction).
- Before work resumes, it needs one profiled session, like the other two games.

## What Pitoco changes in code for this rig

Already in place:

- **Split GPU threads (front and back):** the Switch 2's hardware command front end runs as two CPU threads.
- **Running a frame ahead:** on by default for Mario Kart World and, since v0.4.9, for Ocarina (with frame overlap copies). The game builds frame N+1 while the GPU threads finish frame N.
- **Ocarina real-time step patch,** and the game thread sleeps instead of holding a core while it waits on the present fence.
- **Process priority and RAM:** the process runs at high priority with a raised working-set minimum (`SetProcessKeepInRam`), so Windows trims other programs before the game's memory.

New in this build:

- **Render core:** on CPUs with six or more physical cores of two threads each (`Common::GetRenderCorePlan`), the last physical core goes to the GPU back thread and the Vulkan worker. The six emulated CPU cores and the GPU front thread stay on the other five.
  - Without it, Windows often runs the back thread beside a busy emulated core on the same physical core, where each gets roughly 60–70% of the core.
  - `EDEN_NX2_RIG_CORES=0` turns it off.
- **Asynchronous presentation by default:** the back thread no longer waits once per frame for the Vulkan worker to drain and for a swapchain image.

Expected effect: the back thread gets 15–30% more throughput. That would bring Mario Kart World from ~42 to ~35 ms and Ocarina's field from ~38 to ~32 ms. This is an estimate and is not measured yet.

## What 60 fps needs on this PC

All three games declare 60 fps. With the back thread at 26–34 ms per frame, 60 fps needs it to do the same frame in ~16 ms. The options, in order of cost:

1. **More CPU for the back thread:** this build's render core and asynchronous presentation.
2. **Cheaper draws on the back:**
   - Ocarina: skip re-checking 12 MB storage bindings that had no CPU write since their last bind.
   - Mario Kart World: image views, buffer updates and flush work, about 150 ms/s together.
3. **Fewer front/back handshakes:** each wait for a GPU-built list empties the back's queue. Earlier attempts that only moved these waits gained nothing (see the waits notes), so the fix must remove the dependency, not the wait.
4. **Not re-translating unchanged work:** replay command lists the game repeats every frame. Upstream Eglantine has a different route to the same goal: VTX-HLE, a high-level NVN graphics path that maps the game's graphics calls straight to Vulkan.
   - Upstream measured Mario Kart World at about 60 fps with it on a high-end PC.
   - Ocarina ran at about 10 fps with it.
   - It is about 4 MB of code that Pitoco does not have.

Settings that cost the game's CPU time, as they stand in the user's configuration (choices left to the user):

- CPU accuracy **Accurate**: every memory access is bounds-checked, and atomics go through the global exclusive monitor. **Auto**, the default, skips both.
- "Let CPU Clocks speed up the Switch 2 timer" **on** with CPU Clocks **Boost**: the game's clock runs 1.7× real time.
