# Procedural World Generation Debugging and Monitor

The terrain debug component draws chunk state, streaming ranges, and surface measurements in the gameplay world. PWG Monitor records frame timing, terrain generation, memory, and streaming in Unreal Editor and saves each recording to disk. Use the overlay to inspect a location and the Monitor to see how terrain behaves over time. Gameplay queries and streaming callbacks are covered in the [PWG API reference](ProceduralWorldGeneration_API.md).

See [Biome streaming verification](Verification/Biome_07.md) for the Play In Editor routes, recorded timings and foliage performance findings.

## Contents

- [Quick start](#quick-start)
- [Terrain debug overlay](#terrain-debug-overlay)
- [Console commands](#console-commands)
- [Blueprint and native API](#blueprint-and-native-api)
- [PWG Monitor](#pwg-monitor)
- [History graphs](#history-graphs)
- [Recording files](#recording-files)
- [Troubleshooting](#troubleshooting)

## Quick start

1. Enable the **ProceduralWorldGeneration** plugin and open a level with an `APWGTerrainManager` or a Blueprint derived from it.
2. In the Level Editor, open **Window → PWG Monitor**. **Auto-record PIE** is enabled by default. Start Play In Editor (PIE) to capture the terrain session, or select an editor world and manager and click **Start Recording** to capture an editor-only workflow.
3. During PIE, run the commands below from the gameplay console to see chunk bounds, generation states, and viewer-chunk information.

   ```text
   pwg.Debug 1
   pwg.Debug.Bounds 1
   pwg.Debug.Generation 1
   pwg.Debug.ColorMode Generation
   ```

4. Reproduce the issue. Click **Stop** in the Monitor or end PIE. Use **Recordings → Open current folder** to inspect the export. In the gameplay console, `pwg.Debug 0` turns off the in-world overlay.

## Terrain debug overlay

Each terrain manager creates a `UPWGTerrainDebugComponent`. The component applies its **Debug Settings** during BeginPlay and refreshes the overlay on its own tick after the terrain manager. Debugging starts disabled by default. The stored defaults enable chunk bounds, chunk-coordinate labels, and current-chunk screen information once the overlay is enabled.

### Chunk labels and colors

Bounds, coordinates, LOD labels, generation labels, and collision labels have individual switches. The LOD label shows **current**, **desired**, and **requested** in that order. Current is the most recently applied visual mesh LOD. Desired is what streaming wants now. Requested is the outstanding visual request. An unset LOD is stored as `INDEX_NONE` and displayed as `-`.

| Color mode | How to interpret it |
|---|---|
| **Visibility** | A registered gameplay streaming source takes color priority (orange). Other chunks are green if visible and gray if hidden. |
| **LOD** | Uses the current visual LOD. Each level from 0 to 6 has its own color. Unset or out-of-range values use the fallback color. |
| **Generation** | **Idle** means noise is absent and unrequested. **Noise Pending** means a noise request exists. **Noise Ready** means noise is available without a ready visual mesh or a pending mesh LOD. **Mesh Pending** is a mesh request before the first ready visual. **LOD Transition** is a mesh request while a previous visual is ready. **Visual Ready** means the visual is ready with no pending mesh LOD. |
| **Collision** | **Not Required** (gray), **Ready** (green), **Pending** (yellow), or **Missing** (red). **Missing** means collision is required and neither ready nor requested at the snapshot. |

Color modes affect the chunk bounds and optional surface tint. Terrain tint requires a dynamic material in slot 0 of the terrain mesh. The material must use the `DebugTintColor` vector and `DebugTintStrength` scalar parameters. The component clears tint and labels when the relevant features are disabled or play ends.

The chunk draw distance is measured in world XY from the viewer to each chunk’s bounds. A value of zero includes only bounds that contain or touch the viewer. The current-chunk screen display reports the chunk coordinate, all three LODs, generation and readiness states, visibility, and gameplay streaming-source membership. It displays **Current Chunk: Not Loaded** when the viewer’s coordinate has no assigned chunk.

### Streaming ranges and sources

The view (blue), retention (purple), and collision (cyan) rings are centered on the manager’s viewer location. The retention ring uses the larger of the configured retention distance and the current maximum view distance. Source markers are centered on registered gameplay streaming sources. Positive source radii draw rings. Source priority colors default to gray for Low, white for Normal, orange for High, and red for Critical.

### Surface inspector

| Mode | Position sampled |
|---|---|
| **Mouse** | Deprojects the cursor from the first player controller. A visibility trace selects a hit on a chunk owned by this manager and ignores the controller’s pawn. When the trace yields no qualifying hit, a forward intersection with the horizontal reference plane can provide approximate XY coordinates within the trace distance. |
| **Viewer** | Uses the viewer XY position in the manager’s latest snapshot. |
| **Fixed** | Uses `InspectionLocation`, a world XY coordinate in centimetres. |

After selecting XY, the inspector tries the loaded terrain query. If it cannot obtain a surface and **Allow Procedural Inspection** is enabled, it evaluates the procedural terrain at the same XY. The readout identifies **Generated** or **Procedural** data and shows chunk and sample coordinates, world position, noise, elevation, normal, slope in degrees, grade in percent, and terrain classification. The crosshair and optional arrows mark the sample, normal, and downhill direction. The downhill arrow appears where the projected gravity direction has length. Treat the displayed height and normal as height-field measurements. Use collision readiness and a physics trace for exact contact.

To sample an exact point and then return to the cursor, enter the following commands while playing. `InspectAt` enables both the overlay and the inspector. `InspectorMode Mouse` changes the mode and leaves the inspector active.

```text
pwg.Debug.InspectAt 12500 -8700
pwg.Debug.InspectorMode Mouse
pwg.Debug.Inspector 0
```

### Debug settings

The console tables below give the defaults and arguments for command-backed settings. Set the following additional fields in the component’s **Details** panel or through `SetDebugSettings`.

| Settings | Defaults and purpose |
|---|---|
| `CircleSegments` | 96 segments per ring, clamped to 12–256. |
| `InspectionLocation` and `InspectionTraceDistance` | `(0, 0)` in Fixed mode and a 10,000,000 cm trace limit in Mouse mode. The trace limit has a 1 cm minimum. |
| `VisibleChunkColor`, `HiddenChunkColor`, `StreamingSourceChunkColor`, `TextColor` | Green, RGB (100, 100, 100), orange, and white. |
| `LODColors` and `InvalidLODColor` | Defaults for LOD 0–6 are RGB (0, 220, 83), (140, 219, 70), (228, 216, 66), (242, 161, 60), (237, 83, 83), (172, 101, 220), and (77, 140, 219). The fallback is RGB (100, 100, 100). |
| `IdleColor`, `NoisePendingColor`, `NoiseReadyColor`, `MeshPendingColor`, `LODTransitionColor`, `VisualReadyColor` | RGB (100, 100, 100), (230, 200, 60), (0, 200, 200), (77, 140, 219), (172, 101, 220), and (0, 220, 83). |
| `ViewDistanceColor`, `RetentionDistanceColor`, `CollisionDistanceColor` | Blue, purple, and cyan. |
| `LowPriorityColor`, `NormalPriorityColor`, `HighPriorityColor`, `CriticalPriorityColor` | RGB (100, 100, 100), white, orange, and red. |
| `CollisionReadyColor`, `CollisionPendingColor`, `CollisionMissingColor`, `CollisionNotRequiredColor` | Green, yellow, red, and RGB (100, 100, 100). |
| `InspectionMarkerColor`, `InspectionNormalColor`, `InspectionDownhillColor` | White, yellow, and red. |

## Console commands

PWG registers these commands in non-Shipping builds. Execute them in a gameplay world such as PIE or a running Development game. Each command updates every valid terrain manager’s debug component in the command’s world and logs how many were updated. Use the component API to target one manager. Unreal’s debug drawing controls whether line and marker primitives are available, and on-screen messages require a non-Shipping build.

Boolean commands accept `0`, `1`, `false`, or `true`. Text values are case-insensitive. With no argument, each component toggles its current value. Numeric commands require one finite number. All defaults below describe a newly constructed settings struct. A map or Blueprint can override them.

### Boolean commands

| Command | Settings field | Default | Effect |
|---|---|---|---|
| `pwg.Debug` | `bEnabled` | Off | Enables the component tick and overlay. |
| `pwg.Debug.Bounds` | `bDrawChunkBounds` | On | Draws the chunk boundaries. |
| `pwg.Debug.Coordinates` | `bDrawChunkCoordinates` | On | Shows chunk coordinates in world labels. |
| `pwg.Debug.LOD` | `bDrawChunkLOD` | Off | Shows current, desired, and requested LOD in world labels. |
| `pwg.Debug.Generation` | `bDrawGenerationState` | Off | Adds the generation state to world labels. |
| `pwg.Debug.Collision` | `bDrawCollisionState` | Off | Adds the collision state to world labels. |
| `pwg.Debug.Sources` | `bDrawStreamingSources` | Off | Draws gameplay streaming-source markers and rings. |
| `pwg.Debug.Retention` | `bDrawRetentionDistance` | Off | Draws the retention ring. |
| `pwg.Debug.ViewDistance` | `bDrawViewDistance` | Off | Draws the view-distance ring. |
| `pwg.Debug.CollisionDistance` | `bDrawCollisionDistance` | Off | Draws the viewer’s collision-distance ring. |
| `pwg.Debug.Stats` | `bShowRuntimeStatistics` | Off | Updates a settings flag that the current overlay does not read. Use PWG Monitor or the manager’s log functions for statistics. |
| `pwg.Debug.Foreground` | `bDrawInForeground` | On | Uses foreground depth priority for debug primitives. Off uses world depth priority. |
| `pwg.Debug.CurrentChunk` | `bShowCurrentChunk` | On | Shows the viewer’s chunk information on screen. |
| `pwg.Debug.SurfaceTint` | `bDrawSurfaceTint` | Off | Applies the active color mode to supported terrain materials. |
| `pwg.Debug.Inspector` | `bShowSurfaceInspector` | Off | Shows the surface inspector while the overlay is enabled. |
| `pwg.Debug.InspectorProcedural` | `bAllowProceduralInspection` | On | Allows procedural evaluation when the loaded query fails. |
| `pwg.Debug.InspectorMarker` | `bDrawInspectionMarker` | On | Draws the surface crosshair. |
| `pwg.Debug.InspectorNormal` | `bDrawSurfaceNormal` | On | Draws the normal arrow. |
| `pwg.Debug.InspectorDownhill` | `bDrawDownhillDirection` | On | Draws the arrow along the downhill direction. |

### Numeric commands

| Command | Settings field | Default | Accepted range and effect |
|---|---|---:|---|
| `pwg.Debug.LineThickness` | `LineThickness` | 5 | Minimum 0. Thickness for bounds and rings. |
| `pwg.Debug.TextScale` | `TextScale` | 1.5 | Minimum 0.1. World label scale. |
| `pwg.Debug.Distance` | `DebugDrawDistance` | 150000 | Minimum 0 cm. Range for drawing chunks, their labels, and tint relative to the viewer. |
| `pwg.Debug.RefreshInterval` | `RefreshInterval` | 0.1 | Minimum 0.01 s. Overlay tick interval. |
| `pwg.Debug.VerticalOffset` | `VerticalOffset` | 100 | Signed centimetres. Positions world debug drawing above or below the reference geometry. |
| `pwg.Debug.ScreenTextScale` | `ScreenTextScale` | 1.5 | Minimum 0.1. Current-chunk and inspector screen text scale. |
| `pwg.Debug.TintStrength` | `SurfaceTintStrength` | 0.65 | Applied value clamps to 0–1. |
| `pwg.Debug.InspectorMarkerSize` | `InspectionMarkerSize` | 200 | Minimum 1 cm. Crosshair half-width. |
| `pwg.Debug.InspectorNormalLength` | `InspectionNormalLength` | 500 | Minimum 1 cm. Length of the normal and downhill arrows. |
| `pwg.Debug.InspectorPlaneHeight` | `InspectionPlaneHeight` | 0 | Signed world Z in centimetres for the Mouse mode fallback. |
| `pwg.Debug.InspectorLineThickness` | `InspectionLineThickness` | 2 | Minimum 0. Thickness for inspector lines and arrows. |

### Mode and position commands

| Command | Arguments | Effect |
|---|---|---|
| `pwg.Debug.ColorMode` | `Visibility`, `LOD`, `Generation`, or `Collision` | Sets `ColorMode`, which defaults to `Visibility`. Console values `Generation` and `Collision` map to `GenerationState` and `CollisionState` in C++ and Blueprint. |
| `pwg.Debug.InspectorMode` | `Mouse`, `Viewer`, or `Fixed` | Sets `InspectionMode`, which defaults to `Mouse`. |
| `pwg.Debug.InspectAt` | Two finite numbers, world `X Y` in centimetres | Enables the overlay and inspector, selects Fixed mode, and stores the coordinates. |

The console reports invalid arguments and invalid worlds in the Output Log. It logs the update count even when the gameplay world contains no terrain managers. The commands change live component settings for that world.

## Blueprint and native API

In Blueprint, get the component from the terrain manager with **Get Terrain Debug Component**. Use **Set Debug Enabled** to toggle the overlay, or read **Get Debug Settings**, modify the desired fields with **Set Members in Terrain Debug Settings**, and pass the result to **Set Debug Settings**. Applying the full struct replaces the component’s settings and clamps supported numeric values.

| Type and function | Exposure | Behavior |
|---|---|---|
| `APWGTerrainManager::GetTerrainDebugComponent()` | BlueprintPure and C++ | Returns this manager’s debug component. |
| `UPWGTerrainDebugComponent::SetDebugEnabled(bool bEnabled)` | BlueprintCallable and C++ | Applies the master switch and updates component tick and visuals. |
| `UPWGTerrainDebugComponent::IsDebugEnabled() const` | BlueprintPure and C++ | Returns the stored master switch. |
| `UPWGTerrainDebugComponent::SetDebugSettings(const FTerrainDebugSettings& InSettings)` | BlueprintCallable and C++ | Replaces and applies the settings. |
| `UPWGTerrainDebugComponent::GetDebugSettings() const` | BlueprintPure and C++ | Returns a settings copy. |
| `UPWGTerrainDebugComponent::GetDebugSnapshot() const` | C++ | Returns a const reference to the cached snapshot. The enabled component updates it on tick and clears it when disabled. Copy the snapshot if it needs to outlive a refresh. |
| `APWGTerrainManager::BuildDebugSnapshot(FTerrainDebugSnapshot& OutSnapshot) const` | C++ | Builds a fresh terrain snapshot on the game thread. The Monitor uses this path and can record with the overlay disabled. |
| `APWGTerrainChunk::SetDebugTint(const FLinearColor& Color, float Strength)` and `ClearDebugTint()` | C++ | Apply or remove material-instance tint for a chunk. The enabled overlay can reapply its tint on the next refresh. |

Add `ProceduralWorldGeneration` to the consuming module’s dependencies. The following example changes one valid manager from the game thread.

```cpp
#include "Debug/PWGTerrainDebugComponent.h"
#include "Terrain/Actors/PWGTerrainManager.h"

void ShowTerrainCollisionDebug(APWGTerrainManager& Manager)
{
    if (UPWGTerrainDebugComponent* Debug = Manager.GetTerrainDebugComponent(); IsValid(Debug))
    {
        FTerrainDebugSettings Settings = Debug->GetDebugSettings();
        Settings.bEnabled = true;
        Settings.bDrawCollisionState = true;
        Settings.bDrawCollisionDistance = true;
        Settings.ColorMode = ETerrainDebugColorMode::CollisionState;
        Debug->SetDebugSettings(Settings);
    }
}
```

### Snapshot data

- `FTerrainDebugSnapshot` contains viewer position, chunk world size, view and retention ranges, collision distance, chunk and source counts, active readiness requests, and the arrays of assigned chunks and registered sources. Pooled chunks contribute to the pooled count.
- `FTerrainDebugChunkData` contains chunk coordinate, world location, XY bounds, the three LODs, visibility, noise/visual/collision readiness, and request flags. `bRequiredByStreamingSource` indicates that a registered gameplay source covers the chunk.
- `FTerrainDebugStreamingSourceData` contains the source GUID and its `FTerrainStreamingSource` settings.
- `FTerrainDebugSchedulerData` contains pending and active/outstanding counts for noise, mesh, and collision, plus completed results waiting for application. `GetTotalPendingTasks()` and `GetTotalActiveTasks()` sum their respective categories.

### Profiling and log functions

Use the game thread for manager-level profiling control and snapshots. On a selected terrain manager, **Print Profiling Statistics** and **Print Memory Statistics** are **Call In Editor** actions that write to the Output Log. The underlying functions are available in C++.

| `APWGTerrainManager` function | Behavior |
|---|---|
| `StartProfiling()` | Starts a new terrain timing capture if idle and initializes request tracking for the new capture. |
| `StopProfiling()` | Ends timing capture and preserves the retained timing data for inspection. |
| `ResetProfiling()` | Clears timing data. During an active capture, the manager also replaces the request tracker for the new capture period. |
| `IsProfilingEnabled() const` | Reports whether timing capture is enabled. |
| `GetTerrainProfiler() const` and `GetTerrainRequestTracker() const` | Return the underlying shared pointers, which can be empty before profiling starts. |
| `BuildProfilingSnapshot(FTerrainProfilingSnapshot& OutSnapshot) const` | Copies the timing summary, including per-operation statistics and retention counters. |
| `PrintProfilingStatistics() const` | Logs timing duration, sample and overwrite counts, and per-operation count, average, minimum, maximum, and total milliseconds. |
| `BuildMemorySnapshot(FTerrainMemorySnapshot& OutSnapshot) const` | Measures the manager’s currently tracked allocations, geometry, and texture estimates. `APWGTerrainChunk::BuildMemorySnapshot(FTerrainChunkMemoryData& OutMemoryData) const` provides the per-chunk data. |
| `PrintMemoryStatistics() const` | Logs the memory snapshot in bytes and MiB, with detailed resident and async accounting and separate texture estimates. |

`bProfileOnBeginPlay` can start terrain profiling during gameplay initialization. `ProfilingHistoryCapacity` defaults to 16,384, sets retained terrain timing and request history capacities when their collectors are created, and is separate from the Monitor’s frame-history capacity. Let the Monitor control profiling while it records. An external stop or reset can invalidate operation attribution or leave gaps in the export.

## PWG Monitor

Open **Window → PWG Monitor** in the Level Editor. The Monitor records one terrain manager at a time, with frame timing measured at the editor process level and terrain statistics scoped to the selected manager. Its recording session is owned by the editor module, so closing the tab leaves an active recording running.

### Controls and recording lifecycle

| Control or state | Behavior |
|---|---|
| **World** and **Manager** | Select an editor or PIE world and one of its terrain managers by actor label. Selection is locked while a session is Running or Paused. |
| **Start Recording** | Starts a manual recording for the selected manager in the selected editor or PIE world. It requires a valid selection and an inactive session. |
| **Stop** | Ends capture, preserves the last completed recording in memory, and starts finalizing the disk export. |
| **Auto-record PIE** | On by default. Starts capture when a PIE world with a valid manager is discovered. It may retry discovery for managers that spawn after PIE starts. Automatic capture uses the first eligible PIE world in the discovery order. An already-selected valid manager in that world is preferred. |
| **Hitch threshold (ms)** | Defaults to 50 ms. Frames at or above the threshold are hitches. Set it before recording. The input range is 1–10,000 ms and the slider range is 1–250 ms. |
| **Inactive**, **Running**, **Paused** | Inactive can display the last completed recording. Running samples the selected manager. Pausing PIE pauses frame sampling. The Monitor may continue taking terrain and memory snapshots, and elapsed session time includes the pause. Resuming PIE resumes frame sampling. |

For a specific PIE instance in a multi-world run, turn off **Auto-record PIE** before entering PIE, select that instance and manager, and click **Start Recording**. A manual recording starts a fresh terrain capture. Automatic PIE can adopt already-running terrain profiling from BeginPlay, so some terrain measurements can predate the Monitor’s frame capture. Beginning PIE ends any active editor recording. Ending PIE, losing the selected manager or world, and shutting down the editor module also end the relevant capture.

### Dashboard pages

| Page | What to use it for |
|---|---|
| **Overview** | Recent FPS, worst frame, tracked memory and observed peak, hitches, assigned chunks, and applied generation requests for the current or last completed capture. |
| **Frames** | Recent and recording-wide frame times and FPS, recorded and stored frame counts, hitch totals and thresholds, and individual hitch correlations. Click a hitch row to inspect it. With no selection, the details show the worst and latest hitches. |
| **Generation** | Pending and outstanding noise, visual mesh, and collision requests, plus completed results awaiting submission. Compare average scheduler wait, worker wait, generation, result delivery, submission wait, and submission. Expand **Full request statistics** for outcomes, worker effort, applied latency, and discarded generation time. |
| **Operations** | Per-operation count and average, maximum, minimum, last, and total milliseconds. The page also shows the timing duration and retained/overwritten sample counts. |
| **Memory** | Measured, resident, assigned, pooled, and async allocations, estimated texture data, and detailed geometry and payload counts. |
| **Streaming** | Assigned, pooled, visible, and ready counts, source and readiness-request counts, and an inventory of assigned chunks with LOD, visibility, and readiness. **Required** marks coverage by a gameplay streaming source. |
| **Recordings** | Current or last recording and export status, plus saved session directories. Use **Open current folder**, **Open recordings root**, **Refresh directories**, or **Open selected folder**. Saved sessions are browsed as files. The live dashboard displays its current or last completed capture. |
| **History** | Time-series graphs and visible-interval statistics for the current or last completed capture. |

Dashboard tables provide sortable column headers. Use **Filter rows…** on tables that show a filter box. Terrain and scheduler summaries refresh nominally at 5 Hz. Detailed memory updates nominally at 1 Hz with a final refresh when the manager is still available. Startup and shutdown can add extra snapshots. The engine frame capture runs per frame while active and unpaused.

### Reading generation and memory statistics

- **Pending** work is queued for dispatch. **Outstanding** scheduler work may still be on a worker or waiting for the game thread to apply a result. Read the completed-result count alongside it. An increase in completed results with long submission waits points to the submission stage.
- **Applied latency** measures time from enqueue through the applied terminal outcome. Stage averages may use different request populations. Use measured request latency for an end-to-end comparison. Requests still outstanding at stop are outside terminal outcome totals.
- **Operation timings** are inclusive elapsed scope times. Nested scopes, waits, and concurrent workers can overlap. Use them to locate expensive phases, and use hitch coverage or a trace when you need non-overlapping frame attribution.
- **Measured total** combines tracked resident and current async allocations. Memory rows include both subtotals and their components. Texture pixel-payload estimates are reported separately. GPU and cooked physics allocations are outside this accounting. Monitor peaks are highest sampled values during the capture. Async peaks come from the scheduler lifetime, and the overall async peak is measured across concurrent payloads.

### Reading a hitch

The Monitor clips retained terrain timing scopes to the recorded frame interval. **Covered ms** counts the union of measured game-thread work. **Exclusive** time assigns each covered segment to one scope, while **inclusive** times can overlap. **Unattributed** time covers the rest of the frame, including uninstrumented work and missing samples. Worker overlap is shown separately. Use the largest individual overlaps to locate relevant operations and, when available, their chunk, LOD, and request ID.

**Available** means the timing capture covers the frame and the retained history passes the coverage checks. **Partial** means the capture started late or may have overwritten needed operation samples. **Unavailable** means the terrain timing capture could not be matched. Correlation is a measurement of overlap. Use an Unreal Insights trace to investigate what caused a hitch. When tracing is active, PWG emits recording and PIE bookmarks and `PWG/` counters for correlation with engine activity.

## History graphs

Choose a metric and use **Full**, **1s**, **5s**, **10s**, **30s**, or **60s** to set the visible time window. **Pan** moves a fixed window through a longer session, and **Latest** takes the window to the newest time. **Log(1+y) scale** changes the display scale. Click the plot to read nearby samples or the reconstructed value at the cursor. Red bands mark retained hitch intervals.

| Metric | What each point or segment means |
|---|---|
| **Frame duration (ms)** and **Instantaneous FPS** | Samples are positioned at frame end. Instantaneous FPS is `1000 / frame duration in ms`. The interval’s aggregate FPS uses frame count divided by total frame time. Pauses and missing frames appear as gaps. |
| **Sampled pending requests** and **Sampled outstanding tasks** | Scheduler counters observed at terrain snapshot time. Outstanding also plots completed results awaiting application. Activity between snapshots can be missed. |
| **Reconstructed pending requests** | Step counts from retained terminal request records, spanning enqueue to dispatch or cancellation before dispatch. |
| **Reconstructed dispatched requests** | Step counts from dispatch through terminal outcome, including result waiting and submission. Both reconstructed graphs show a lower bound from retained finalized requests. They omit requests still outstanding in the snapshot and work enqueued outside recording. |
| **Measured memory (MiB)** | Sampled measured total, resident, and current async allocations, plus a separate texture estimate. |
| **Chunk readiness and residency** | Sampled assigned, visible, noise-ready, visual-ready, collision-ready, and pooled chunk counts. |
| **Applied request latency (ms)** | One point at the terminal time of each retained applied request. |
| **Worker generation duration (ms)** | One point at worker completion time for each retained terminal record with completed worker work, including results later discarded. |

For sampled and per-request metrics, **Visible interval statistics** summarize the retained points in the visible window, with count, minimum, mean, median, P95, P99, and maximum. Reconstructed counts use peak and time-weighted mean. In-memory history is bounded. The Monitor retains up to 16,384 frame samples, 1,024 hitch correlations, and 18,000 samples each for terrain and memory. Request history uses the selected manager’s profiling capacity. The history panel reports retained ranges and counts where available. Consult the exported files and export status for longer captures.

## Recording files

Each capture creates a folder under the project’s Saved directory.

```text
Saved/ProceduralWorldGeneration/Profiling/Session_YYYYMMDD_HHMMSS_<recording-id>/
```

Times ending in `_s` are seconds relative to the Monitor’s monotonic recording start, while durations ending in `_ms` are milliseconds. A negative relative time can represent terrain activity captured before the Monitor started. Missing request-stage timestamps are empty. `SessionInfo.json` contains the UTC start and end times when available, recording ID, mode, world and manager, end reason, and threshold.

| File | Contents |
|---|---|
| `SessionInfo.json` | Session identity, timing origin, metadata, and completion state. |
| `FrameMetrics.csv` | Frame sequence, engine frame number, time interval, duration, and hitch flag. |
| `TerrainOperations.csv` | Timed terrain scopes, thread ID, and optional chunk, LOD, and request data. |
| `StreamingMetrics.csv` | Sampled chunk residency, visibility and readiness, sources, required chunks, and readiness requests. |
| `SchedulerMetrics.csv` | Sampled pending and outstanding counts by task type and completed results. |
| `GenerationRequests.csv` | Retained terminal requests by type, coordinate, LOD, outcome, and queue, worker, delivery, and terminal times. |
| `MemoryMetrics.csv` | Measured, estimated, and categorized bytes and geometry counts. |
| `AsyncMemoryMetrics.csv` | Current, peak, and cumulative bytes and active and registered payload counts by category. |
| `Hitches.csv` | Hitch intervals, thresholds, coverage flags, game-thread attribution, worker overlap, and correlation cost. |
| `HitchOperations.csv` | Operation totals per hitch, including inclusive and exclusive elapsed time. |
| `HitchLargestOverlaps.csv` | Largest individual scope overlaps with chunk, LOD, and request metadata where available. |
| `Events.log` | Timestamped recorder lifecycle events, including PIE pause and resume when observed. |
| `Summary.json` | Final frame, terrain, operation, memory, request, and hitch summary. |
| `OperationSummary.csv` | Final timing statistics aggregated by operation. |
| `RequestSummary.csv` | Final counts, worker effort, and latency statistics by task type. |
| `RequestOutcomes.csv` | Terminal outcome counts by task type. |
| `WorstHitchOperations.csv` | Operation breakdown for the worst observed hitch. |
| `ExportStatus.json` | Finalization marker with `complete` or `partial`, dropped batch count, write failure count, known capture gap, and last error. |

Within one recording, match `Hitches.csv` to `FrameMetrics.csv` using `frame_sequence` from the hitch and `sequence` from the frame. Use `correlation_sequence` to find the hitch’s operation rows and individual overlaps in the two hitch detail files.

The writer runs asynchronously. **Finalizing export** means disk writes are still draining. **Marker present** in the directory list only confirms that `ExportStatus.json` exists. Open the marker and check `status` before using the files for a comparison. A partial export can result from dropped write batches, write failures, missing data streams, overwritten samples, or a changed timing capture. A missing marker can mean the writer is still running, finalization was interrupted, or the marker could not be written.

## Troubleshooting

| Symptom | Check |
|---|---|
| Console reports **No valid gameplay world** | Run the command from the gameplay console in PIE or a Development game. A Level Editor world supports manual Monitor recording but is outside the debug command’s world filter. |
| Console says **Updated 0 terrain debug components** | Check the selected gameplay world and confirm it contains a valid terrain manager instance. |
| Overlay is active but chunks are missing from it | Enable bounds or labels, increase `pwg.Debug.Distance`, and check whether chunks are assigned in **Streaming**. The draw-distance filter uses viewer XY. |
| Surface tint has no visible effect | Check the active dynamic material and its two debug tint parameters, and ensure the chunk is within the overlay’s draw distance. |
| Inspector reports **No valid inspection location** | In Mouse mode, confirm cursor deprojection and the reference-plane intersection. Try `pwg.Debug.InspectorMode Viewer` or `pwg.Debug.InspectAt X Y` to bypass cursor selection. |
| Inspector reports **Terrain data unavailable** | Check loaded noise readiness, enable `pwg.Debug.InspectorProcedural 1` for fallback, and verify that the manager has usable generation settings. |
| `pwg.Debug.Stats 1` produces no readout | Use **PWG Monitor**, **Print Profiling Statistics**, or **Print Memory Statistics**. |
| **Start Recording** is disabled | Stop any active session and select a valid world and terrain manager. In PIE, verify that the manager has spawned and the world is still running. |
| Terrain capture starts but looks empty | Check the selected world and manager. An editor world records what it executes. Generate chunks or reproduce the gameplay workload in PIE to capture terrain activity. |
| Hitch correlation is partial or operation rows are missing | Check the profiler’s retained/overwritten counts and whether timing was stopped or reset during recording. Use the export status and an engine trace to investigate missing intervals. |
| Saved folder has data but shows **Not finalized / unknown** | Check whether the session or writer is still active, then refresh the directory list and inspect `ExportStatus.json` when available. |

## Source reference

- Runtime settings, commands, and drawing. [Debug settings](../Source/ProceduralWorldGeneration/Public/Debug/PWGTerrainDebugSettings.h) · [Console commands](../Source/ProceduralWorldGeneration/Private/Debug/PWGTerrainDebugCommands.cpp) · [Debug component](../Source/ProceduralWorldGeneration/Private/Debug/PWGTerrainDebugComponent.cpp)
- Editor session, dashboard, and history. [Monitor session](../Source/ProceduralWorldGenerationEditor/Private/Monitoring/PWGMonitorSession.cpp) · [Dashboard](../Source/ProceduralWorldGenerationEditor/Private/Widgets/SPWGMonitor.cpp) · [History panel](../Source/ProceduralWorldGenerationEditor/Private/Widgets/SPWGHistoryPanel.cpp)
- Export file definitions and correlation. [Session recorder](../Source/ProceduralWorldGenerationEditor/Private/Recording/PWGSessionRecorder.cpp) · [Hitch correlation](../Source/ProceduralWorldGenerationEditor/Private/Profiling/PWGHitchCorrelation.cpp)
