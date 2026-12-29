# Biome 07 streaming verification

Tested in UE 5.9 Development Editor on Windows, Core i9-14900K and RTX 4060 Ti, using the StoneToSpace project and DevelopProceduralWorld. Unreal MCP ran both Python scripts inside the editor. The map uses 240 m chunks, seed 0, regional terrain, three meadow layers, 2 submissions per frame and a 2 ms soft submission budget.

## Reproduce

1. Open DevelopProceduralWorld with the stock manager and profiling on Begin Play enabled. Start Play In Editor with the camera pawn at XY zero. Simulate leaves the player controller without a possessed pawn, which makes the manager use its own location.
2. Run [verify_biome_streaming.py](verify_biome_streaming.py) through Unreal Python. Leave camera input idle. Wait for the PWG07 done entry in the Output Log. It checks settled states after fixed delays. On slower hardware inspect outstanding tasks before interpreting a failed checkpoint.
3. Run [profile_biome_streaming.py](profile_biome_streaming.py) separately. Wait for PWG07 bench finished. The control removes the three layer references on the PIE copy only. The last pass restores them. For the slower pass change the final call to `measure(unreal, slow=True)`. Stop PIE after completion.
4. Subtract the PWG profiler totals and counts at the start of each pass from those at the end. Divide each time difference by the corresponding count difference. The operation summaries are cumulative. Nested times overlap. Editor post-tick deltas include the editor, rendering and test driver. They are not isolated game-thread timings or packaged frame rates.

## Streaming results

All 20 checkpoints passed. The route crossed the first chunk boundary at 120 m, reached 2,160 m, returned, crossed to negative X and regenerated. The origin switched through LOD 0–4 with 58,081, 15,121, 4,441, 2,481 and 1,801 vertices. It hid beyond 1,320 m and was recycled beyond 1,920 m. Distances here are from the origin centre, including the 120 m half-width.

- All 16 east-edge comparisons matched at every one of the 241 shared vertices within 0.001 cm. Loaded and procedural samples agreed on elevation, dominant biome and sampled weights at the boundary and 0.25 cm to either side.
- The origin returned with a different chunk actor. Its 13,225 instances and sampled local translations matched on return and after regeneration. LOD 1 had 13,247 instances. Projection onto different triangles can change eligibility, so identical placement across different LODs is not guaranteed. The test checks settled geometry and selected translations, not every rendered frame or every blade.
- Collision switched off beyond the configured 360 m from chunk bounds. The origin had no foliage beyond 240 m from its bounds. The profiler reported 0 MiB of current async payloads at both settled snapshots and a 29.944 MiB peak. Measured resident allocations were 163.269 MiB after regeneration and 173.447 MiB after travel. These figures exclude some engine and GPU allocations and do not establish leak behaviour.

## Performance results

The stress route moves 4 m per tick for 720 m each way. Each pass samples 360 frame intervals after regeneration and settling. The slower run moves 0.25 m per tick for 300 m each way over 2,400 intervals. Speed varies with frame time.

| Pass | Median ms | P95 ms | Max ms | Frames over 50 ms |
| --- | ---: | ---: | ---: | ---: |
| Meadow 1 | 11.19 | 56.36 | 95.58 | 26 |
| No foliage 1 | 10.29 | 18.84 | 41.47 | 0 |
| No foliage 2 | 10.13 | 18.88 | 27.29 | 0 |
| Meadow 2 | 11.25 | 56.51 | 99.71 | 25 |
| Slower meadow | 10.93 | 14.28 | 90.58 | 11 |

| PWG mean ms per operation on stress route | Meadow | No foliage |
| --- | ---: | ---: |
| Terrain update | 6.65–6.78 | 1.38–1.41 |
| Chunk visibility update | 1.53–1.55 | 0.066–0.068 |
| Worker mesh generation | 2.20–2.30 | 2.25–2.28 |
| Mesh submission | 5.55–5.70 | 1.19–1.26 |
| Visual mesh section creation | 0.41–0.42 | 0.42 |

**Open performance issue.** Foliage adds substantial work to visibility transitions and mesh submission. Even the slower pass had clusters of stalls close to 120 m and 240 m. The control removes all foliage and cannot isolate climate evaluation from placement, instance uploads or rendering. The soft submission budget cannot interrupt one long operation. Visibility changes also trigger synchronous layer builds outside that budget.

Profile layer projection, biome evaluation and instance submission separately before changing scheduling. Prioritize avoiding redundant builds when a replacement mesh is pending and bounding game-thread instance work. Repeat the same runs after optimization, check recycled chunk ownership and verify in a packaged build before setting a shipping performance target.

## Foliage optimization rerun

The same Play In Editor scripts ran on the same machine and map after moving foliage projection and climate evaluation to worker threads. A shared limit of 4,096 new instances per frame and a 1.5 ms soft foliage budget were active. The original terrain submission settings stayed unchanged. Camera edge scrolling caused position drift on an initial attempt. That run was discarded and camera movement input was disabled on the PIE pawn for the controlled run.

All 20 checkpoints and 16 full shared-edge comparisons passed. The origin again had 13,225 instances at LOD 0 and 13,247 at LOD 1. At rest the three layers returned to 158,270 grass clumps, 4,411 Starblooms and 2,099 Sunpoppies. The automation suite also compared every transform and tint in a small test layer uploaded in slices of seven.

| Route | Median ms before → after | P95 ms before → after | Max ms before → after | Frames over 50 ms before → after |
| --- | ---: | ---: | ---: | ---: |
| Meadow 1 | 11.19 → 12.47 | 56.36 → 23.69 | 95.58 → 30.31 | 26 → 0 |
| No foliage 1 | 10.29 → 10.82 | 18.84 → 22.15 | 41.47 → 68.92 | 0 → 3 |
| No foliage 2 | 10.13 → 10.28 | 18.88 → 18.41 | 27.29 → 26.44 | 0 → 0 |
| Meadow 2 | 11.25 → 11.19 | 56.51 → 21.69 | 99.71 → 28.37 | 25 → 0 |
| Slower meadow | 10.93 → 10.96 | 14.28 → 12.80 | 90.58 → 26.88 | 11 → 0 |

The mean of the two fast meadow P95 values fell from 56.44 to 22.69 ms, about 60%. Across the 3,120 meadow intervals there were zero frames over 50 ms, down from 62. The first bare control had three outliers and the first meadow median increased. This run demonstrates an improvement in the slowest meadow frames, with normal editor timing variation still present.

| Fast meadow operation, mean ms | Before | After |
| --- | ---: | ---: |
| Terrain update | 6.65–6.78 | 2.09–2.33 |
| Chunk visibility update | 1.53–1.55 | 0.093–0.104 |
| Mesh submission | 5.55–5.70 | 1.54–1.71 |
| Worker mesh generation | 2.20–2.30 | 2.30–2.85 |

Each fast pass still recorded 316 mesh submissions. Foliage submission now runs separately within the terrain update, so the terrain update and frame timings are the best overall comparisons. The task limits bound outstanding builds by count. The terrain memory monitor excludes the new foliage snapshots and pending transform buffers. Its reported 0 MiB of current async payloads at rest therefore cannot establish total foliage memory usage.

An additional rapid reversal check moved the pawn every three ticks across LOD and foliage thresholds, jumped to +2,160 m and −2,160 m and returned to the origin. All three global layer counts recovered. Streaming can display partial foliage while batches fill. No packaged test or frame-by-frame visual pop-in assessment was performed.
