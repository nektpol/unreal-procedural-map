# Surface 08 verification

The workstation was also being used for another Unreal project during these tests. CPU, GPU and memory contention may have affected both configurations. Treat timings as indicative. The measurements cannot isolate the cause of individual spikes. Repeat on an otherwise idle machine before setting a performance budget.

Keep the 16-slice library at 1024² on this desktop configuration. Full-resolution array allocations rose by 26.69 MiB. The 0.010 ms difference in median moving GPU time is smaller than the variation between passes. These are warm UE 5.9 Development Editor results from StoneToSpace, Windows 11, D3D12, Core i9-14900K and RTX 4060 Ti 16 GB. The PIE viewport reported 2140 × 1222, dynamic resolution and VSync were off. The internal shading resolution was not independently measured.

## Streaming and LOD

All 20 checkpoints in DevelopProceduralWorld passed. The origin crossed LOD 0 through 4, hid at 1,320.01 m, recycled by 1,920.01 m and returned. The route reached 2,160 m, crossed the negative X boundary and ended with full regeneration. Across the 17 visible stops, 561 paired edge samples agreed on surface IDs, indices, weights and library slice mappings. Both sides bound the expected three arrays and a grid. The 16 positive-side geometry comparisons matched at all 241 vertices per shared edge. The starting 13,225 origin foliage instances and sampled transforms returned after recycling and regeneration. Collision and environment checks passed.

After a separate 3-tick rapid reversal sequence including jumps to ±2,160 m, the active count returned to 101. All 101 loaded chunks used the expected arrays and 33 × 43 lookup textures. The pool contained 148 actors versus 121 before the jumps. Another 1,650 paired X/Y border samples across a 5 × 5 region matched, covering all eight keys. Checks cover settled states. They cannot exclude individual frames of popping during uploads.

## Timing

[Per-pass CSV and pooled values](Surface_08.csv). Four passes per library, ordered 16/6/6/16/6/16/16/6. Each pass regenerated the terrain, settled for at least 3 seconds, then recorded 510 frames with Unreal CSV Profiler. Used zero-based rows 20–109 at rest and 120–479 moving 4 m per tick for 720 m each way. Transition timing can vary by a few frames with render latency. P95 uses nearest rank. Values in ms.

| Metric | Six shared | Sixteen dedicated |
| --- | ---: | ---: |
| Stationary GPU median / p95, 360 frames each | 10.036 / 10.689 | 10.066 / 10.800 |
| Moving GPU median / p95, 1,440 frames each | 12.085 / 13.932 | 12.095 / 13.705 |
| Moving total frame median / p95 | 13.141 / 23.534 | 13.328 / 22.071 |
| Moving worst total frame | 47.152 | 50.761 |
| Moving frames above 50 ms | 0 | 1 |

The six-slice control reconstructs the earlier map pairings from original source textures with shared grass normals and neutral packed maps. Both use the current shader, environment, foliage, scale and mapping settings. The old Alpine pairing has no secondary layer. This compares two complete texture configurations, not a pure slice-count microbenchmark or a historical binary. Moving pass GPU medians ranged from 12.040 to 12.096 ms for six and 12.001 to 12.220 ms for sixteen. No consistent GPU slowdown or improvement was resolved.

The 50.761 ms frame in the fourth pass followed a 50.129 ms game-thread sample with 20.791 ms of garbage collection. GPU time on the long frame was 11.600 ms. This association does not establish a single cause. Separately, a 16-slice slow run at 0.25 m per tick over 300 m each way measured 13.10 ms median, 20.39 ms p95, 55.38 ms maximum and one interval over 50 ms in 2,400 editor post-tick intervals. This slow pass used the earlier Python timer, not the GPU profiler.

## Memory

Unreal ListTextures reported all six arrays at 1024² with 11 mips resident after the runs. Converted the reported KB to MiB using 1024.

| Allocation | Six | Sixteen | Change |
| --- | ---: | ---: | ---: |
| Colour DXT1 | 4.0625 | 10.75 | +6.6875 |
| Normal BC5 | 8.0625 | 21.375 | +13.3125 |
| Packed ARH DXT1 | 4.0625 | 10.75 | +6.6875 |
| Total MiB | 16.1875 | 42.875 | +26.6875 |

The 48 source packages occupy 49.58 MiB on disk and the three generated array packages 49.02 MiB. These are editor files. Both libraries could stay resident during profiling. The median local GPU counter during movement was 4,575.7 MB for six and 4,572.2 MB for sixteen. Process physical memory rose from 7,293.8 MB at the first stationary pass to 8,316.7 MB at the last. After the slow pass and explicit garbage collection it measured 8,056.9 MB at rest with local GPU usage of 4,435.3 MB. Editor caches, actor pools and regeneration confound process counters. The remaining growth warrants a longer isolated soak before making a leak or system RAM attribution. No packaged or lower-end GPU measurements were taken.

## Reproduction

1. Open DevelopProceduralWorld. Start PIE at the origin, disable camera movement with the pawn's set_camera_movement_enabled(False) and set location to (0,0,6192) cm. Run [verify_surface_streaming.py](verify_surface_streaming.py) with its file path available as __file__. Wait for PWG07 done. Stop PIE.
2. Run [prepare_surface_control.py](prepare_surface_control.py) outside PIE. Leave the scratch assets unsaved. In a fresh PIE session run [profile_surface_streaming.py](profile_surface_streaming.py) and leave camera input idle until Surface08 benchmark finished. Run ListTextures in the console. Use [summarize_surfaces.py](summarize_surfaces.py) with the eight CSV paths in chronological order.
3. Run [reverse_surface_streaming.py](reverse_surface_streaming.py), wait for the return and allow terrain to settle before sampling the central grid. Run [profile_biome_streaming.py](profile_biome_streaming.py) with the final call set to measure(unreal, slow=True) for the additional traversal.
4. Stop PIE and run [remove_surface_control.py](remove_surface_control.py) to discard the four scratch assets. Unreal asset deletion may clear undo history. This test never assigns the control to the editor-world manager.
