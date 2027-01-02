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

- There is no profile this month. The only session on file is 2.5 minutes on the emulated GPU before 0.5.5: 31.7 fps on average, 18.3 at the lowest.
- **Resolution:** the game scales its own resolution by the GPU time it reads. On the emulated GPU it reads none and stays at its maximum (2880x1620 in the town). On VTX-HLE with the GPU clock on Normal it follows the real GPU time, down to 1440x810 with its upscaler, or DLSS, on top. Boost and Overclock divide that time by 4 and 16, which holds the resolution up again.
- **Preset (0.5.6):** Graphics path **VTX-HLE (NVN)** and CPU accuracy **Auto**, next to GPU clock Normal.
- **Terrain copies (0.5.5):** upstream's `da51bbbf72` no longer downloads a texture that a copy overwrites whole. Upstream measured 27.9 to 43.5 fps in the opening tunnel, on its own PC.
- Pitoco waits for each Bananza frame (`frames_ahead` 0). Running ahead rewrote data the GPU thread was still reading, which caused freezes, crashes and rubber-banding.
- It shares the same paths as the other two games: split GPU threads, the same back-thread costs, and heavy compute (voxel destruction).
- Before work resumes, it needs one profiled session, like the other two games.

## What Pitoco changes in code for this rig

Already in place:

- **Split GPU threads (front and back):** the Switch 2's hardware command front end runs as two CPU threads.
- **Running a frame ahead:** on by default for Mario Kart World and, since v0.4.9, for Ocarina (with frame overlap copies). The game builds frame N+1 while the GPU threads finish frame N.
- **Ocarina real-time step patch,** and the game thread sleeps instead of holding a core while it waits on the present fence.
- **Process priority and RAM:** the process runs at high priority with a raised working-set minimum (`SetProcessKeepInRam`), so Windows trims other programs before the game's memory.

Tried and reverted (v0.5.0, Dec 17):

- **Render core:** the GPU back thread and the Vulkan worker got the last physical core; the emulated CPU cores and the GPU front thread were confined to the other five.
- **Asynchronous presentation by default.**
- **Result in the user's session:**
  - Mario Kart World races went from 40–45 ms to 50–54 ms.
  - In Ocarina's field the present fence wait came back (20–40 ms), with frames of 35–93 ms.
  - The back thread's busy time stayed the same (~816 ms/s), so the cores it lost hurt more than its own core helped.
- **Lesson:** this CPU has no spare core. Taking one core away from the rest slows the emulated CPU and the front by more than the back gains. Gains must come from doing less work, not from moving it.

## Cost map from the v0.5.0 session (Dec 17)

Source: the user's session log of December 17 (Ocarina 55–470 s, Mario Kart World 517–2,500 s), the profiler reports in it, and the two games' pipeline cache files read offline.

### Mario Kart World, one frame of a race (~50 ms, ~20 fps)

| Work | Per frame | Cost each |
| --- | --- | --- |
| Draws on the back (2,670 draws) | 19 ms | 7.1 µs: buffer updates 1.0, flush work 0.9, stage buffer binds 1.7, image views 0.7, pipeline lookup 0.5, handles 0.4, the rest 1.9 |
| Engine methods on the back (83,000) | 16 ms | 0.19 µs; 38% of 3D register writes set the value already there |
| Compute dispatches on the back (160) | 2.6 ms | 16 µs |
| Command parsing on the front | 25 ms | |
| Macros on the front | 7 ms | |

The back is busy about 41 ms of the 50 ms; the rest it waits on the front. The front waits on the back for GPU-built lists and macro memory reads. On a Switch 2 all of this runs in the GPU's hardware front end and costs no CPU time.

### Ocarina of Time, Hyrule Field

- **Pipeline building on the GPU thread:** shader translation for pipelines met for the first time, per 10 s: 3.0 s, 0.7, 1.6, 0.7, 0.2, **5.1 s (450 pipelines)**, 1.9, 0.9, 1.3, 0.8, 0.9, 0.8 (131–264 s). Up to half the back thread went to translation. This explains the 67–93 ms frames of that stretch, more than the render-core change did.
- **Per-draw work** at other times: stage buffer binds up to 9 µs each (303 ms/s), fences 144 ms/s.
- **RAM:** 95% in use, 750 MB free, 19,000 page faults/s.

### Why pipelines were translated again: the cache files

| | Ocarina | Mario Kart World |
| --- | --- | --- |
| Graphics pipelines in the cache | 10,760 | 5,467 |
| Built for the previous NVIDIA driver (596.x) | 8,375 | 4,319 |
| Built for the current driver | 2,385 | 1,148 |
| Distinct shader sets | 4,276 | 2,477 |
| Old-driver pipelines without vertex layouts in the key | 4,538 | 2,650 |

- **Driver version in the key:** the pipeline key includes the driver version. After the user's driver update no cached pipeline matched. Each one was translated again on the GPU thread the first time the game drew it, while all the old ones were still built at boot and held in RAM for nothing.
- **Vertex layouts in the key:** the device check that turns off `VK_EXT_vertex_input_dynamic_state` on NVIDIA drivers older than 580.119 reads NVIDIA's version wrongly. It masks the top 3 bits and uses Vulkan's minor-version layout, so every NVIDIA driver from 512 on counts as "older". The vertex layout therefore stays in the key, which nearly doubles the number of pipelines (Ocarina: 4,538 → 8,375).

### Settings changed during the session

- **At 312 s,** in Ocarina, "GPU accuracy" went from Low to High and "GPU fence behavior" from Immediate to Default.
- **GPU thread split:** High accuracy stops the split ("the accuracy settings need the caches on the front"). It ran on one thread until accuracy was set back to Low at 349 s, and stopped again at 417 s.
- **Fence behavior:** it stayed at Default for the rest of the session, Mario Kart World included. So the session's Mario Kart World numbers are not a clean comparison with v0.4.9.

### Order of work that follows from the map

1. **Rebuild old-driver pipelines for the current driver at load,** instead of translating them again mid-game (v0.5.2).
2. **Correct the NVIDIA version check for dynamic vertex input.** This changes the key, so cached keys must be converted at load or the whole cache is translated once more.
3. **Then the per-draw and per-method costs above,** which no cache fix removes. On this CPU they are the 60 fps wall: 35 ms of back work per Mario Kart World frame.

## What 60 fps needs on this PC

All three games declare 60 fps. With the back thread at 26–34 ms per frame, 60 fps needs it to do the same frame in ~16 ms. The options, in order of cost:

1. **Cheaper draws on the back:**
   - Ocarina: skip re-checking 12 MB storage bindings that had no CPU write since their last bind.
   - Mario Kart World: image views, buffer updates and flush work, about 150 ms/s together.
2. **Fewer front/back handshakes:** each wait for a GPU-built list empties the back's queue. Earlier attempts that only moved these waits gained nothing (see the waits notes), so the fix must remove the dependency, not the wait.
3. **Not re-translating unchanged work:** replay command lists the game repeats every frame. Upstream Eglantine has a different route to the same goal: VTX-HLE, a high-level NVN graphics path that maps the game's graphics calls straight to Vulkan.
   - Upstream measured Mario Kart World at about 60 fps with it on a high-end PC.
   - Ocarina ran at about 10 fps with it.
   - Pitoco has it since it moved to Eglantine v1.0.1, with v1.1.0's speed work since 0.5.5. See "Mario Kart World on VTX-HLE" below.

Settings that cost the game's CPU time, as they stand in the user's configuration (choices left to the user):

- CPU accuracy **Accurate**: every memory access is bounds-checked, and atomics go through the global exclusive monitor. **Auto**, the default, skips both.
- "Let CPU Clocks speed up the Switch 2 timer" **on** with CPU Clocks **Boost**: the game's clock runs 1.7× real time.

## Mario Kart World on VTX-HLE (0.5.5)

The user's v0.5.4 session of December 23 ran Mario Kart World on the emulated GPU, with FIFO VSync and CPU accuracy Accurate:

| Stretch of the log | Frame time | Rate |
| --- | --- | --- |
| Light scenes (3,269–3,444 s) | 17.0–17.3 ms | ~58 fps |
| First heavy stretch (2,940–3,244 s) | 36–45 ms | 22–28 fps |
| Last heavy stretch (3,627–3,837 s) | 42–46 ms | 22–24 fps |

At 3,601 s the game waited 3.6 ms of a 33.4 ms frame for the GPU fence, so the RTX 3060 was not the limit there either.

What 0.5.5 changes for it:

- **Base:** Eglantine v1.1.0. Its VTX-HLE replay skips unchanged mirrors, batches page arming and uploads, reuses uniform snapshots and descriptor lookups, and submits GPU work earlier.
- **Preset:** the recommended settings for Mario Kart World now include Graphics path **VTX-HLE (NVN)** and CPU accuracy **Auto**, next to Mailbox VSync. They are saved for that game only. Ocarina of Time stays on the emulated GPU.
- **Shader caches:** the emulated GPU's caches are moved to `emulated_gpu_backup` when a game starts on VTX-HLE, and moved back when it starts on the emulated GPU again. Before, the switch deleted them.
- **Timer reads:** with CPU Clocks on Boost or Overclock, every read of the guest counter left JIT code, although that setting does not change a Switch 2 game's counter. The read is inlined again.

**Shader freezes (0.5.5, second test build).** Upstream excludes Mario Kart World from the rule that skips a draw while its pipeline builds, so each new pipeline stopped the whole game: 283 blocking builds over 50 ms and no skipped draw in the 66-minute session of December 23. Pitoco applies the same rule as in other games. An object can appear a moment late the first time it is seen. Draws into one-off targets, full-screen passes and draws that store to memory still wait. Turning off **Use asynchronous shader building** brings the old behaviour back.

Upstream's drives on an unnamed PC, before v1.1.0, averaged between 22 and 49 fps depending on the area. Compare the `nvn last 600 presents` lines of `eglantine_log.txt` with the table above. The first races on VTX-HLE build new pipelines and will stutter.

## Ocarina of Time (0.5.5, third test build)

The user's session of December 26 ran about four hours on the emulated GPU with the first 0.5.5 test build: 69% of the 10 s windows at 55 fps or more, 18% under 35 fps. The user reported moments where the picture sped up after a freeze and the sound didn't keep up, and low rates around Hyrule Field and Hyrule Market.

| Windows (600 presents) | Frame | Wait for the frame's fence |
| --- | --- | --- |
| Full speed (787) | 16.7 ms | 3.3 ms |
| 33–40 fps (136) | 27.4 ms | 17.0 ms |
| Under 33 fps (168) | 33.6 ms | 21.3 ms |

The fence wait covers both the GPU threads on the CPU and the RTX 3060. This log can't separate them.

What changes:

- **No fast-forward after a freeze:** the real-time step patch averaged a freeze of up to 2 s into the frame time, so the game then ran at several times its speed until the lost time was made up. One frame can now raise the average only a little. A lasting low frame rate still runs in real time.
- **Scenery freezes:** seven waits for task/mesh pipelines took 11.3 s of the session, the longest 4.8 s and 4.1 s. Ocarina now also skips such a draw without a depth test or into a target it hasn't drawn before. Scenery can appear a moment late, and a one-off capture could miss it. Draws that still wait now say why in the log.
- **Microphone retries:** the game opens a microphone, and on this PC opening it failed about once a second, 13,800 times. Retries now back off to once a minute. Output still retries every second.
- **Pipelines kept on a 16 GB PC:** the limit that keeps unused pipelines asked for 16 GiB, and Windows reports slightly less. 493 of the 640 pipelines built during play had been built before and thrown away. When memory is low they are still all dropped.
- **From upstream's nightly:** semaphore waits settle without emptying the GPU thread's queue (`584e6c62f1`, `620731c6ae`), and an attachment that a draw also samples is copied only where it changed (`ea3771743c`).
- **Preset:** CPU accuracy **Auto**.
- **Log:** a line reports when the game's sound wasn't ready in time.

## Mario Kart World and Bananza on upstream's December 26 version (0.5.6)

Pitoco merges Eglantine `1c6b6e8fc7` (December 27, late).

- **Replay thread (13–20 ms per frame in the December 23 session):** command lists are expanded on several threads, submission moves to the encoder thread, and uniform pages that are rewritten all the time are no longer write-protected. The reserved replay core only applies to CPUs with performance and efficiency cores, so not to this one.
- **Shaders:** programs are prepared when the game creates them and recorded pipelines are rebuilt in the order the game loads them. The cache format changes from 20 to 22, but the separate recording of seen pipelines keeps its format, so they are rebuilt from it.
- **Unready draws:** upstream leaves out a whole shape, its depth pass included, while its pipeline is built, but still makes Mario Kart World wait. Pitoco leaves shapes out there too, so a race doesn't stop for new pipelines.

## Ocarina of Time on the third 0.5.5 test build (December 27)

| Stretch | Average | Fence wait |
| --- | --- | --- |
| 1055–1580 s | 57 fps | 12 ms |
| 1950–2905 s, taken to be Hyrule Field on Epona | 30 fps | 29 ms |

- **Freezes:** the longest wait for a pipeline fell from 4.8 s to 0.53 s. Every draw that still waited had an occlusion count running.
- **RAM:** Windows reported low memory in part of the slow stretch, but 24–26 fps also occurred with memory free and no pipeline built. It is not the main cause.
- **The path's own limit:** upstream measured 34.2 to 36.9 presents/s in Hyrule Field on the emulated GPU (RTX 4060 Laptop), with the batching that 0.5.6 adds. On VTX-HLE its field route rose from 25.0 to 29.3, so switching path does not help there yet.
- **CPU or graphics card:** 0.5.6 logs the CPU time of both GPU threads and the time from the last one to the frame's fence, so the next session answers this.
- **Logs:** 0.5.6 keeps the last six logs before the current one instead of one.

## Ocarina of Time on 0.5.8 (December 27)

- **Double speed:** the game's own configuration had the frame pacing mode at 120 FPS. On VTX-HLE the emulated display then ran at 120 Hz, and the real-time step never goes below one 60 Hz step, so light scenes (title, cutscenes) ran up to twice as fast. Ocarina is now held at 60 there whatever the mode, like Mario Kart World.
- **CPU, not graphics card:** on the emulated GPU the frame's fence completed 0.01 ms after the back thread. In slow scenes the front thread used 15–26 ms and the back thread 17–38 ms of CPU per frame.
- **VTX-HLE warms up:** one 30-minute session, same settings, frame rate over windows of actual play:

| Time | Average | Pipelines built |
| --- | --- | --- |
| 300–600 s | 27.8 fps | 853 |
| 600–900 s | 29.8 fps | 417 |
| 900–1200 s | 40.8 fps | 274 |
| 1200–1500 s | 42.0 fps | 389 |
| 1500–1870 s | 55.7 fps | 244 |

The route differed between rows, so this is a trend, not a benchmark.

- **Preset:** Graphics path VTX-HLE, frame pacing 60 FPS and speed limit 100%. Mario Kart World and Bananza get the same. Ocarina also gets render target 1080p and DLSS Replacement "NVIDIA DLSS", because this PC's monitor is 1080p. The game's 1920x1080 picture is then drawn at 1440x810, and DLSS builds the game's 2560x1440 output from it.
- **DLSS Replacement "Game's own DLSS":** that network cannot run here, so the setting used to end in FSR 1, even with NVIDIA DLSS turned on. It now runs NVIDIA DLSS when "Use NVIDIA DLSS" is on.
- **GPU clock on this path:** Boost and Overclock divide the GPU time that a Switch 2 game reads by 4 and 16. The PC's card does not run faster. The CPU clock has no effect.
- **Closing the window:** the shaders are saved about 6 s after the request. Freeing the game's memory then took 10 to 25 s more, and the window looked stuck. Pitoco now exits 1.5 s after the shaders are saved (`ExitOnceShadersAreSaved`). When they are not saved in time, it waits up to 20 s longer before it gives up; before, it could exit without saving them.
- **Open:** one 0.5.8 session with DLSS lost the Vulkan device at a scene start, 20 s after DLSS first ran (log of December 27). The cause is unknown. "AMD FSR" is the fallback.
- **Saving:** the box that saves the recommended settings to the game's configuration is now ticked by default. Before, accepted settings only lasted for one launch.

## Pokémon Legends: Z-A (0100F43008C44000) on 0.6.0 (December 29)

- **Edition:** the copy starts the original Switch program. The log has no "Switch 2 program" line, unlike Mario Kart World. The Switch 2 program would be 0400F43008C44001. This one therefore has no VTX-HLE path and no DLSS network, and DLSS Replacement has nothing to replace.
- **Discarded shaders:** memory was low for about 80% of the session. Pitoco then kept no unused pipeline longer than 60 s. In play, 30 to 105 pipelines a minute were built again after being discarded, which cost the GPU thread up to 345 ms a minute and skipped draws. With 16 GB of RAM it now keeps about 1,000 while memory is low (`PipelineBudget`).
- **Frame times:** this path logged none. `Game frames: last 600 at ...` now gives the rate and the slow frames for every game.
- **Open:** the picture going sharp and soft. The game's own dynamic resolution and temporal anti-aliasing are likely, but not confirmed.

## Switch 2 games failing to start on 0.6.0 (December 29)

- **Symptom:** Mario Kart World and Ocarina closed during loading, with `host_offset + length <= backing_size` in the log.
- **Cause:** `ReinitializeIfNecessary` only compared "4 GB" with "more than 4 GB". With Memory Layout at 8 GB, anything started first left an 8 GB buffer, and the 12 GB layout of a Switch 2 game did not replace it. "Start in Home Menu" was on, so the home menu always ran first and failed.
- **Fix:** the buffer is now made again whenever the layout differs. Without the fix, Memory Layout at 4 GB avoids the crash.

## Pokémon Legends: Z-A on 0.6.1 (December 30)

- **Symptom:** 29.5 to 30 fps in most windows until about 260 s, then 21 to 27 fps. The median frame stays at 33.3 ms, so the slowdown is separate stalls of 100 to 350 ms.
- **Not shaders or translation:** one pipeline was built in that stretch, and almost no game code was translated.
- **RAM:** Windows reported low memory at 31.5 s and never took it back. By 40 s the four guest cores had each prepared about 865,000 blocks of known game code. The same number of blocks from another ARM program takes 404 MiB per core on Linux, so about 1.6 GiB in total. Mario Kart World did it on six cores.
- **Change:** a core only prepares code after it ran some of the game itself, and all cores stop while memory is short (`ShouldCompileAhead`, `HasSpareMemory`). The code left out is translated when the game reaches it, about 15 µs per block.
- **Not proven:** that the low memory causes these stalls. The emulated GPU path now logs `[frame] slow present` with texture upload, GPU wait, file read, page faults and free RAM, like VTX-HLE.

## Z-A and Bananza on 0.6.2 (December 31)

**Pokémon Legends: Z-A**

- Stalls of 100 to 390 ms come in bursts, every 4 to 6 frames, while the city streams in. Standing still runs at 30.0 fps.
- In those frames about 95% of the time is CPU work of the GPU thread. File reads, texture uploads, GPU waits and shaders are close to zero. Stalls also happen with few page faults, so low RAM is not the main cause.
- Three texture copies on that thread did far more work than the data they moved: a strip copied into a tiled image read and wrote the whole image, an inline upload did the same, and a copy between pitch and tiled memory kinds went 16 bytes at a time. They now touch only the block rows they change (`TouchedBlockRows`) and convert whole GOBs at once (`CopyTiledKind`).
- Test machine, without a GPU: a 16 MiB image filled in strips of 32 lines went from 313 to 5.6 ms, 4 MiB between memory kinds from 7.3 to 1.5 ms. The bytes are the same as before.
- Not proven: that Z-A uses these copies in its stalls. The slow-frame log now names `dma_copy`, `inline_upload`, `image_join`, `cache_trim`, `memory_flush`, `memory_map`, `buffer_join` and `gpu_draw`.
- The GPU is about 15% busy at 1X resolution.

**Donkey Kong Bananza**

- 60 fps in light scenes, 40 to 50 in larger ones and about 29 in the heaviest (p50 34.5 ms). There the replay thread needs 27.7 ms of CPU per frame, 23.4 of it for draws.
- Ten upstream commits that lower the cost per draw were taken over one by one. `37cd75360f` measured 14.7 to 12.7 ms at 9,000 draws in this game. Not taken: `888571048c` and `ba55fdc39d`, which need larger changes.

## Draw replay on 0.6.4 (January 2)

- Mario Kart World and Bananza are both held back by the CPU work of the replay thread. On 0.6.3 Mario Kart World averaged 52.0 fps over 8 minutes (12.0 ms replay per frame, no change from 0.6.2), and Bananza 52.9 fps over 11 minutes with a low of 31.5.
- 0.6.4 takes over upstream `888571048c`: it reuses the pass scan for draw and counter lookups, checks texture slots once per submission and remembers more image sets. Its gathering of vertex data across split mappings, texture table memo and page heat tests belong to other commits and were left out.
- Not taken: the later replay commits up to `a4f18a12a5`, which build on larger changes. Upstream measured Bananza's map at about 38 to 40 fps with that one.
- To fall back: 0.6.3 (`12354eb72e`).
