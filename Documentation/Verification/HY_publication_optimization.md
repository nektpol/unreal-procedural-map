# Hydrology region replacement profiling

Unreal 5.9 development PIE on DevelopProceduralWorld, using the HY 16 content, probe, route, and 2140 × 1222 viewport. The instrumented baseline and optimized build each ran two three-capture sequences at the river probe. The first repeated center X = 0 three times. The second used X = 0, 1, 0. Both began with an empty hydrology cache. Moving to X = 1 can require planning even though the cache was retained. Each publication capture contains 180 frames. The separate streaming captures use the existing off/on/on/off sequence at both the origin and river.

| Publication scenario | Baseline game-thread publication (ms) | Optimized (ms) |
| --- | ---: | ---: |
| Cold, two independent runs | 1,393–1,407 | 180–184 |
| Same center, two replacements | 340–356 | 88–89 |
| Neighboring center | 154 | 128 |
| Return to original center | 1,443 | 180 |

The cold foliage refresh fell from 1,280–1,289 ms to 64–66 ms. Each active cosmetic distance batch now tests the union of matching masks in one transform pass and removes covered instances in descending index order with swap removal. The remaining clumps keep their original world transforms. Resolved procedural records that compare equal retain their spatial entries and generate no terrain or foliage invalidation. The modifier library's **Registry → Reuse Unchanged Procedural Records** setting controls reuse. Road interaction validation runs before the comparison on every replacement.

The optimized repeat captures spent 27–29 ms building the water query index alone. Returning to the original center peaked at 290 ms of game-thread time across the capture, with a 420 ms maximum whole frame including settling. The cold captures still contained 460–470 ms whole frames. These measurements establish a reduction in publication cost. Runtime region replacement still hitches. Workstation load varies, and isolated captures cannot predict shipping frame times.

## Reproduction

In a fresh development PIE session, run verify_hydrology_streaming.py in its default mode at the origin and at the river using the capture_near_river setting. Archive the resulting HY16_run.json and CSV captures after each run. With the river run in place, run profile_publication in a fresh session per sequence. HY_16.json supplies publication_centers_x, lead frames and capture length. For the neighboring region sequence supply [0, 1, 0]. The window_switch mode separately asserts exclusive query coverage, road retention and round-trip signature equality. Use the same seed, library assets, camera position and map for comparison.

HY_publication_comparison.csv gives elapsed request time, peak game-thread time, maximum whole-frame time and peak phase times for each raw capture. Phase columns are nested and some combine channel and shore invocations in the same frame. Use Publish for the synchronous game-thread cost. HY_publication_origin_travel.csv and HY_publication_river_travel.csv contain the individual and pooled streaming captures.

## Streaming results

Both reruns passed with 1,587 river links, seven regional seams, LODs 0, 1 and 3, unload and return. The terrain and collision probes, water level and depth, bank wetness, foliage exclusion and road crossing assertions passed. The separate center round trip retained the authored road and restored the original signature. One hundred query batches took 6.66 ms at the origin run and 5.87 ms in the river run.

| Route, hydrology enabled | Original HY 16 travel median / p95 | Optimized run median / p95 | Optimized run with hydrology off, median / p95 |
| --- | ---: | ---: | ---: |
| Origin | 21.45 / 30.92 ms | 14.43 / 21.67 ms | 13.76 / 24.63 ms |
| River probe | 20.29 / 27.81 ms | 12.03 / 20.40 ms | 11.95 / 22.72 ms |

Each condition pools 720 travel frames. The original river run also took 19.61 ms median with hydrology disabled, versus 11.95 ms in this rerun. The change in workstation conditions affects both controls. Use the instrumented publication scopes above to assess the replacement optimization.

The Development Editor build succeeded and all 37 PWG.Generation automation tests passed.
