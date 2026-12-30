# Procedural World Generation
## API Reference

**Neko Creative Technologies · Unreal Engine C++ / Blueprint**  
**Scope** includes terrain generation, streaming, readiness, geographical and environmental queries.

This reference describes the public gameplay API and supporting native sampling utilities.

## Contents

1. [Conventions and setup](#1-conventions-and-setup)
2. [Terrain lifecycle](#2-terrain-lifecycle)
3. [Coordinates and chunk lookup](#3-coordinates-and-chunk-lookup)
4. [Streaming sources](#4-streaming-sources)
5. [Terrain readiness](#5-terrain-readiness)
6. [Loaded terrain queries](#6-loaded-terrain-queries)
7. [Procedural terrain queries](#7-procedural-terrain-queries)
8. [Data structures and configuration](#8-data-structures-and-configuration)
9. [Native chunk API](#9-native-chunk-api)
10. [Native noise and evaluation utilities](#10-native-noise-and-evaluation-utilities)
11. [Blueprint noise utilities](#11-blueprint-noise-utilities)
12. [Usage patterns and limitations](#12-usage-patterns-and-limitations)

## 1. Conventions and setup

The primary entry point is `APWGTerrainManager`. Place a configured manager in the world and obtain a reference to it from the calling system. Examples assume `TerrainManager` is a valid pointer and run on the game thread. Independent examples are illustrative snippets, not complete actor classes.

```cpp
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Actors/PWGTerrainChunk.h" // For direct chunk access only.
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
```

Add `ProceduralWorldGeneration` to the consuming module's dependencies if the module uses this plugin's C++ API.

| Convention | Meaning |
|---|---|
| `FVector` world location | Unreal world coordinates, in centimetres. |
| `FVector2D` world location | World X/Y in centimetres; elevation is returned separately. |
| `FIntPoint` chunk coordinate | Integer geographical address, relative to the world origin. |
| Sample coordinate | Local noise grid position; fractional values are supported. Sample Y increases towards negative world Y. |
| `Try...` | Returns `true` on success; only use output values on success. |
| LOD | 0 is most detailed; 6 is least detailed; `INDEX_NONE` means no visual LOD requested. |
| Loaded terrain | An assigned chunk whose noise map is available; visual or collision geometry is not necessarily ready. |

Chunk world size is `(MapChunkSize - 1) * GetScaledCellSize()`. For a 241-sample map with a 100 cm cell size and global scale 1, each chunk is 24,000 cm wide. Chunk (0,0) is centred at world origin. Logical samples include shared boundary vertices; padding supplies neighbouring values for normals.

**Blueprint labels:** Pure = BlueprintPure; Callable = BlueprintCallable; Editor = CallInEditor; Native = C++ only. Unless otherwise stated, functions below are members of `APWGTerrainManager` and are `const` for queries.

## 2. Terrain lifecycle

| Function | Exposure | Description | Example |
|---|---|---|---|
| `void GenerateTerrainChunks()` | Callable, Editor | Clears existing terrain actors, refreshes generation configuration and starts generation for current streaming requirements. Does not wait for worker tasks. | `TerrainManager->GenerateTerrainChunks();` |
| `void ClearTerrainChunks()` | Callable, Editor | Clears queued results and destroys managed terrain chunks, including pooled actors. In-flight work may finish but obsolete results are rejected. Normal ticking can generate terrain again. | `TerrainManager->ClearTerrainChunks();` |

Use regeneration when changing generation parameters such as seed, cell size or global scale. Clearing terrain is not a permanent streaming disable operation.

## 3. Coordinates and chunk lookup

| Function | Exposure | Description | Example |
|---|---|---|---|
| `FIntPoint GetChunkCoordinate(const FVector& WorldLocation) const` | Pure | Converts a world position to its owning chunk coordinate using the centred grid. | `auto Coord = TerrainManager->GetChunkCoordinate(FVector(25000, 0, 0));` |
| `FVector GetChunkWorldLocation(const FIntPoint& ChunkCoord) const` | Pure | Returns the world-space centre of a geographical chunk, even if it is unloaded. | `auto Center = TerrainManager->GetChunkWorldLocation(FIntPoint(1, 0));` |
| `APWGTerrainChunk* GetChunkAtCoordinate(const FIntPoint& ChunkCoord) const` | Pure | Returns the currently assigned chunk actor or `nullptr`. Does not spawn a chunk. | `auto* Chunk = TerrainManager->GetChunkAtCoordinate(FIntPoint(1, 0));` |
| `APWGTerrainChunk* GetChunkAtLocation(const FVector& WorldLocation) const` | Pure | Converts world coordinates and looks up the assigned chunk. Returns `nullptr` if absent. | `auto* Chunk = TerrainManager->GetChunkAtLocation(FVector(25000, 0, 0));` |

Chunk actors are pooled. A valid actor pointer can later represent another geographical coordinate. Store chunk coordinates rather than treating actor pointers as permanent geographical identities. Reacquire the actor before subsequent queries.

## 4. Streaming sources

Streaming sources request and retain terrain independently of the camera/pawn. Every registered source implicitly requests noise. Visual geometry and collision are optional and independent. Overlapping sources are combined, selecting the most detailed requested visual LOD and relevant task priorities.

### RegisterStreamingSource

**Callable** — `FGuid RegisterStreamingSource(const FTerrainStreamingSource& Source, AActor* SourceOwner = nullptr)`

Registers a source and returns a unique ID, or an invalid GUID on failure. An optional actor owner causes automatic cleanup when the manager detects that the actor is invalid or being destroyed. An ownerless source must be explicitly removed. Changes take effect during the next terrain update.

```cpp
FTerrainStreamingSource Source;
Source.WorldLocation = FVector(100000, 50000, 0);
Source.Radius = 30000.f;
Source.bRequiresVisual = false;
Source.bRequiresCollision = true;
Source.Priority = ETerrainStreamingPriority::High;
FGuid SourceID = TerrainManager->RegisterStreamingSource(Source, this);
```

### UpdateStreamingSource

**Callable** — `bool UpdateStreamingSource(const FGuid& SourceID, const FTerrainStreamingSource& Source)`

Replaces an existing source's geographical settings without changing its ID or owner. Returns false if the ID or parameters are invalid. Identical settings do not invalidate the cached requirements.

```cpp
Source.WorldLocation = FVector(120000, 50000, 0);
Source.Priority = ETerrainStreamingPriority::Normal;
const bool bUpdated = TerrainManager->UpdateStreamingSource(SourceID, Source);
```

### UnregisterStreamingSource

**Callable** — `bool UnregisterStreamingSource(const FGuid& SourceID)`

Removes a source and its ownership entry. Chunks become eligible for recycling if no other source or camera retention rule requires them. Returns false if the source did not exist.

```cpp
TerrainManager->UnregisterStreamingSource(SourceID);
```

## 5. Terrain readiness

Readiness observes the currently generated terrain. It does not cause generation, pin chunks or enable collision. Register a streaming source separately when an area must become available.

| `ETerrainReadinessType` | Meaning |
|---|---|
| `Noise` | A valid generated noise map exists. |
| `Visual` | Noise and submitted visual geometry exist. Does not require visibility or the latest requested LOD. |
| `Collision` | Collision geometry has been generated and collision is enabled. Current implementation uses synchronous cooking. |
| `Full` | Noise, visual and collision readiness are all satisfied. |

| Function | Exposure | Description | Example |
|---|---|---|---|
| `bool IsChunkReady(const FIntPoint& ChunkCoord, ETerrainReadinessType ReadinessType) const` | Pure | Checks a specific geographical chunk. Missing chunks return false. | `TerrainManager->IsChunkReady(FIntPoint(0, 0), ETerrainReadinessType::Noise);` |
| `bool IsLocationReady(const FVector& WorldLocation, ETerrainReadinessType ReadinessType) const` | Pure | Checks the chunk owning a world position. | `TerrainManager->IsLocationReady(FVector::ZeroVector, ETerrainReadinessType::Collision);` |
| `bool IsAreaReady(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const` | Pure | Checks all chunks intersecting a circular XY region, including missing chunks. Radius zero checks the owning chunk. | `TerrainManager->IsAreaReady(FVector::ZeroVector, 20000.f, ETerrainReadinessType::Visual);` |
| `FTerrainReadinessProgress GetAreaReadinessProgress(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType) const` | Pure | Counts required and ready chunks and returns a readiness fraction. | `auto Progress = TerrainManager->GetAreaReadinessProgress(FVector::ZeroVector, 20000.f, ETerrainReadinessType::Noise);` |
| `FGuid RequestAreaReadiness(const FVector& WorldLocation, float Radius, ETerrainReadinessType ReadinessType)` | Callable | Registers a one-shot readiness observation. Reports progress and completion on later manager updates. Returns an invalid GUID for invalid input. | `FGuid RequestID = TerrainManager->RequestAreaReadiness(Source.WorldLocation, Source.Radius, ETerrainReadinessType::Collision);` |
| `bool CancelAreaReadinessRequest(const FGuid& RequestID)` | Callable | Cancels an outstanding readiness observation, without changing streaming requirements. | `TerrainManager->CancelAreaReadinessRequest(RequestID);` |

### Readiness delegates

Both are BlueprintAssignable dynamic multicast delegates, receiving `(FGuid RequestID, FTerrainReadinessProgress Progress)`.

- `OnTerrainAreaProgressUpdated`: broadcasts initial progress and when the ready chunk count changes. Progress can decrease as chunks become unavailable.
- `OnTerrainAreaReady`: broadcasts once when all required chunks are ready. The request is removed before completion is broadcast.

```cpp
// In the receiving UObject/actor header:
UFUNCTION()
void HandleAreaReady(FGuid RequestID, FTerrainReadinessProgress Progress);

// During initialization:
TerrainManager->OnTerrainAreaReady.AddUniqueDynamic(this, &AMyActor::HandleAreaReady);
PendingRequestID = TerrainManager->RequestAreaReadiness(
    Source.WorldLocation, Source.Radius, ETerrainReadinessType::Collision);

// Handler implementation:
void AMyActor::HandleAreaReady(FGuid RequestID, FTerrainReadinessProgress Progress)
{
    if (RequestID != PendingRequestID)
        return;
    // The requested area is ready at this moment.
}

// During teardown, if the manager is still valid:
TerrainManager->CancelAreaReadinessRequest(PendingRequestID);
TerrainManager->OnTerrainAreaReady.RemoveDynamic(this, &AMyActor::HandleAreaReady);
```

Bind to `OnTerrainAreaProgressUpdated` in the same manner for a progress bar. Filter events by request ID because the delegates are shared by all requests. `Progress.Progress` is a fraction from 0 to 1, not a measure of computational work completed. Readiness is not a guarantee of continued availability after the callback.

## 6. Loaded terrain queries

All functions in this section are BlueprintPure, take a world XY location and return false if the corresponding noise map is unavailable or the requested data cannot be evaluated. They do not require a mesh, texture or collision and do not initiate generation.

### TryGetNoiseValueAtLocation

`bool TryGetNoiseValueAtLocation(const FVector2D& WorldLocation, float& OutNoiseValue) const`

Returns the bilinearly interpolated normalized noise value (normally 0–1).

```cpp
float Noise;
if (TerrainManager->TryGetNoiseValueAtLocation(FVector2D(1250, 8700), Noise))
    UE_LOG(LogTemp, Log, TEXT("Noise: %f"), Noise);
```

### TryGetTerrainHeightAtLocation

`bool TryGetTerrainHeightAtLocation(const FVector2D& WorldLocation, float& OutHeight) const`

Returns absolute world Z in centimetres. Evaluates the height curve at neighbouring grid samples before bilinear interpolation. Independent of active LOD.

```cpp
const FVector2D XY(1250, 8700);
float Height;
if (TerrainManager->TryGetTerrainHeightAtLocation(XY, Height))
{
    FVector SurfaceLocation(XY.X, XY.Y, Height);
}
```

### TryGetTerrainNormalAtLocation

`bool TryGetTerrainNormalAtLocation(const FVector2D& WorldLocation, FVector& OutNormal) const`

Returns an upward-facing, normalized height-field normal derived using central differences across neighbouring interpolated heights.

```cpp
FVector Normal;
if (TerrainManager->TryGetTerrainNormalAtLocation(FVector2D(1250, 8700), Normal))
{
    FQuat Alignment = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
}
```

### TryGetTerrainSlopeAtLocation

`bool TryGetTerrainSlopeAtLocation(const FVector2D& WorldLocation, float& OutSlopeDegrees) const`

Returns the inclination from horizontal in degrees. Flat terrain is 0 degrees; a 45-degree slope has a 100% grade.

```cpp
float Slope;
const bool bSuitable = TerrainManager->TryGetTerrainSlopeAtLocation(FVector2D(1250, 8700), Slope)
    && Slope <= 15.f;
```

### TryGetTerrainTypeAtLocation

`bool TryGetTerrainTypeAtLocation(const FVector2D& WorldLocation, FTerrainType& OutTerrainType) const`

Classifies interpolated normalized noise using the configured terrain palette. Returns false if no usable palette entry is available. Height multiplier and height curve do not affect classification.

```cpp
FTerrainType Type;
if (TerrainManager->TryGetTerrainTypeAtLocation(FVector2D(1250, 8700), Type))
{
    FColor DebugColor = Type.Color;
}
```

### TryGetTerrainSurfaceData

`bool TryGetTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const`

Returns noise, height, normal, slope, geographical coordinates and optional terrain classification in a single query. Missing palette data does not invalidate a successful surface query; check `bHasTerrainType` separately.

```cpp
FTerrainSurfaceData Surface;
if (TerrainManager->TryGetTerrainSurfaceData(FVector2D(1250, 8700), Surface))
{
    FVector Position = Surface.WorldLocation;
    float Grade = Surface.SlopePercentage;
    if (Surface.bHasTerrainType)
    {
        FColor DebugColor = Surface.TerrainType.Color;
    }
}
```

Prefer individual queries when only one property is required. The combined query avoids repeating chunk lookup and coordinate conversion but calculates all surface properties.

## 7. Procedural terrain queries

These functions are BlueprintCallable, with execution pins to control potentially expensive procedural evaluations. They do not load or retain terrain.

### TryEvaluateProceduralSurfaceData

`bool TryEvaluateProceduralSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const`

Evaluates the procedural terrain with registered height edits at a position, regardless of whether a chunk exists. Uses the same seed, chunk-specific offsets, global normalization, height transformation and interpolation rules as regular generation. A 2 × 2 logical sampling window with one-sample padding evaluates 16 noise samples rather than an entire chunk.

```cpp
FTerrainSurfaceData Surface;
if (TerrainManager->TryEvaluateProceduralSurfaceData(FVector2D(5000000, 2500000), Surface))
{
    float Elevation = Surface.Height;
    float Slope = Surface.SlopeDegrees;
}
```

Generation parameters and the height curve must be initialized. Global normalization is required for parity with generated chunks.

`TryEvaluateOriginalSurfaceData` takes the same arguments and ignores registered edits. Use it for foundation sampling or to compare against unmodified ground.

### TryGetOrEvaluateTerrainSurfaceData

`bool TryGetOrEvaluateTerrainSurfaceData(const FVector2D& WorldLocation, FTerrainSurfaceData& OutSurfaceData) const`

Attempts a loaded terrain query first. If it fails, evaluates the procedural terrain with current edits. Useful when loaded status is irrelevant to the caller.

```cpp
FTerrainSurfaceData Surface;
if (TerrainManager->TryGetOrEvaluateTerrainSurfaceData(FVector2D(5000000, 2500000), Surface))
{
    FVector Location = Surface.WorldLocation;
}
```

This function does not guarantee that the area is physically ready for spawning. Use collision readiness and physical queries for exact contact with the collision mesh.

### Environmental queries

Call **Try Get Environment Data** on the terrain manager on the game thread. Pass world XY in centimetres. The query samples a single point without spawning or streaming chunks.

```cpp
FPWGEnvironmentData Environment;
if (Manager->TryGetEnvironmentData(WorldXY, Environment) && Environment.bHasBiome)
{
    const FName Biome = Environment.DominantBiomeId;
    // Use the palette ID for gameplay lookups.
}
```

The optional third argument is an `EPWGEnvironmentQueryMode`.

| Mode | Surface source |
| --- | --- |
| PreferLoaded (default) | Use the loaded noise map if available, otherwise evaluate procedurally. |
| LoadedOnly | Fail if the chunk has no usable noise map. |
| ProceduralOnly | Evaluate from current generation settings even inside a loaded chunk. |

Failure clears the output. On success, `Surface` holds the terrain sample and `bFromLoadedChunk` identifies its source. Check collision and navigation readiness separately. Regenerate after changing terrain settings to keep loaded heights consistent with procedural samples.

`AltitudeMetres` is signed relative to Water Level. Temperature, regional precipitation and local moisture range from 0 to 1. Moisture currently uses rainfall and temperature. The query shares the atlas climate and palette rules.

If no rule applies, the surface and climate remain valid with `bHasBiome` false. Otherwise read the dominant and secondary IDs and weights, or use `BiomeWeights` for every positive contribution. Missing IDs have zero weight. A single contributing biome leaves the secondary ID unset.

## 8. Data structures and configuration

### Hydrology profiles

Include `Hydrology/PWGHydrologyLibrary.h`. The optional `APWGTerrainManager::HydrologyLibrary` is separate from the opt-in flag `bEnableHydrology`. HY 01 provides configuration only. No terrain sampling, water-level queries or crossings are changed.

| Blueprint function on UPWGHydrologyLibrary | Contract |
| --- | --- |
| Validate Hydrology | Pass the owning manager's Modifier Library. Returns success and replaces the error list. Check before selecting profiles. |
| Select River | Normalized flow, clamped to [0,1]. Selects the greatest minimum at or below the input. |
| Select Lake | Meters above sea level. Selects the greatest qualifying lower bound or the lowest available profile. |
| Find Water Definition | Lookup by unique FName across all profiles, including the ocean. Unknown IDs return null. |

Both selectors return null for nonfinite input or empty collections. Use the stable profile key for classification. Multiple water bodies can share a profile.

### Natural hydrology grid

Include `Hydrology/PWGHydrologyGrid.h`. Use the manager on the game thread. Coordinates are world centimeters. Samples contain altitude in meters above the manager's water reference and normalized temperature, precipitation and moisture. Natural inputs exclude the modifier registry, including roads. The HY 01 opt-in flag does not prevent explicit previews.

| Operation | Contract |
| --- | --- |
| Locate Hydrology Region | Floor-based (X,Y) key, minimum included and maximum excluded. |
| Sample Natural Hydrology | Direct terrain-resolution sample at XY. No chunk or region allocation. |
| Request Hydrology Grid | Returns a transient snapshot handle or null and a reason. Keep a Blueprint reference or native UPROPERTY. A rejected request is not queued. |
| Get Grid State | Poll on later frames. Pending, Ready, Failed or Cancelled. Never block the game thread waiting for completion. |
| Read Grid Node | Exact world XY and sample for zero-based local indices through CellsPerRegion inclusive. |
| Sample Grid | Bilinear estimate inside the closed node rectangle. Returns false outside the grid or before readiness. |
| Cancel Grid | Discard a pending or ready handle. Always safe to repeat. |

The manager samples a copy of the terrain and climate settings. Refresh after changing inputs. On native workers, `FPWGHydrologyLayout::Build` takes an immutable `FPWGBiomePreview` and returns a row-major array with X varying fastest. Only complete arrays are published. Shared nodes use the global integer lattice before conversion to centimeters.

**HY 03** snapshots the library's Drainage settings on request. With drainage enabled, a Ready grid exposes `ReadDrainageCell(X,Y,OutCell)` for indices in [0, CellsPerRegion) and `GetDrainageSummary(OutSummary)`. Both return false if results are unavailable. Cell (X,Y) owns node (X,Y), excluding the shared positive edges. A one-step halo captures downhill exits. Add DownstreamStep to local coordinates, wrapping the result into the neighboring region for RegionExit. WatershedOutlet is the terminal cell in the current region. Pair it with Region for a regional watershed key.

`CatchmentKm2 = ContributingCells * cellAreaKm2`. Sum `cellAreaKm2 * lerp(1, Precipitation, RainfallInfluence) * RunoffCoefficient * (1 - Evaporation)` upstream to obtain RunoffKm2. This weighted area is independent of RiverDensity and has no time unit. GeneratedRunoffKm2 equals SinkRunoffKm2 plus ExitRunoffKm2 within rounding error. Connected requests include all upstream contributions within their window.

**HY 04** uses a priority flood seeded from the outside sample ring. The minimum escape elevation is the lowest possible maximum terrain elevation along a path out. Values at or below sea level indicate sea connectivity. Original samples and HY 03 flow remain unchanged. The worker snapshots drainage and lake definitions, with additional array space reserved against the existing regional budget.

- `GetBasinSummary(BasinCount,LakeCount,ResolvedFlow)` returns false until Ready or if analysis was disabled. Use `ReadBasin(Index,Basin)` for the zero-based regional records. Indices are local to the result. LakeId identifies a library profile and can repeat.
- `ReadBasinCell(X,Y,Cell)` uses owned cell coordinates. BasinIndex is -1 on dry ground and sea-connected cells. SurfaceElevationMeters is the ground elevation on dry cells, zero for sea and the spill elevation in depressions. Convert to world Z with `SeaLevelCm + 100 * SurfaceElevationMeters`. DepthMeters is potential depth, including for rejected lake candidates.
- AreaM2 counts flooded cells times cell area. CapacityM3 integrates depth times area. SpillFrom is inside the depression. SpillTo is the adjacent saddle and can lie in the outside ring. Closed basins retain this hypothetical link but terminate at SpillFrom. TouchesBoundary describes footprint contact only. Even interior spill heights can change after regional stitching.
- Cell.Flow and ResolvedFlow use the HY 03 units and include potential overflow. The priority flood resolves filled flats to one escape per basin. Sea cells are terminals. Use the sea flag and profile ID when filtering channel candidates. See `Documentation/Verification/verify_basins.py` for the independent elevation and road checks.

**HY 05** publishes a regional directed graph on the same grid job. `GetRiverNetworkSummary` distinguishes a computed empty graph from unavailable results. Disabling drainage, basin analysis or the river network, or leaving Rivers empty, skips the graph. Use `ReadRiverSegment(Index,Segment)` for indices from zero through SegmentCount minus one and `FindRiverSegment(X,Y)` for spatial lookup (-1 if absent). Segments are ordered by Y then X. Pair Region and FromCell for a spatial key. Array indices belong to the current snapshot.

Each edge represents a single step along resolved flow. FromCell and ToCell are local lower-node coordinates. ToCell may be one step outside the grid at a RegionExit. Use the regional origin plus cell coordinates times SpacingCm for world XY. RiverId resolves through FindWaterDefinition. UpstreamCount zero includes lake sources. OutletBasinIndex and MouthBasinIndex refer to this grid's basin array, or -1. Incoming lake edges terminate even when the target cell hosts the next outlet. DistanceToMouthMeters includes the current step. The path length filter uses the full downstream distance before retaining shared tails. TotalLengthMeters counts each step once.

The worker processes candidates in decreasing contributing cell count with equal counts ordered by local index. Retention runs in reverse. No random choices, profile list order or streaming state determine the topology. See `Documentation/Verification/verify_river_network.py` for concurrent request and road checks.

**HY 06** adds `RequestConnectedHydrologyGrid(CenterRegion, Error)`. With R PrefetchRings, the handle starts at Region = CenterRegion − (R,R). Its side in cells is (2R+1) × RegionStride. `RegionToGridCell` accepts owned local indices in [0,RegionStride). `GridToRegionCell` also wraps one step outside the grid for an exit. Shared nodes use global integer coordinates. The original single-region API is equivalent to zero rings.

All solver indices and watershed outlets are relative to the entire window. Only outer exits remain provisional. Use region plus local cell for a spatial address across windows. Use the same window and input snapshot for topology comparisons. The cache stores complete windows in memory and does not stitch independently requested windows or prefetch on movement.

A matching snapshot reuses work, including pending jobs. `bCacheHit` describes reuse at dispatch. Cache keys include window geometry, noise, height curve, climate, biome rules and captured solver settings and profiles. Profile order is canonical. Cache and concurrency limits, road edits and camera state are excluded. Strong references are retained in least-recently-used order per manager. All live jobs remain subject to the array budget, even after `ClearHydrologyCache`. Snapshot keys and allocator overhead are outside that budget. The last reader leaving a pending job signals cancellation. See `Documentation/Verification/verify_connected_grid.py`.

**HY 08** uses the HY 05 segment index. `GetRiverPathInfo(Index,LengthMeters,Intervals)` returns false for an unavailable path. The original network summary and distance to mouth retain grid distances. Refined length is an approximate arc length. The recommended subdivision count bounds chord lengths using the maximum cubic derivative. `SampleRiverSection(Index,T,Section)` evaluates the cubic parameter in [0,1], which is generally nonuniform in distance. World positions are XY centimeters. Tangent and Right are unit vectors. Width is the full channel span and bank width is per side. Adjacent segments share center and dimensions. Tributaries preserve their approach angles at junctions.

**HY 09** turns the manager's fixed connected grid into transient open corridors. With `bEnableHydrology` set, `GenerateTerrainChunks` queues `RebuildRiverCarving`. Call `RequestRiverCarving(false)` for a local refresh. Passing true approves all review contacts for that batch. Hard rejections always apply. Check `bRiverCarvingPending` and `RiverCarvingError`, then use terrain readiness for the loaded mesh and collision. `ClearRiverCarving` cancels outstanding work and removes provider entries. Active IDs derive from the global lattice address of the originating cell. `GetRiverCarvingCount` reports committed entries even if the latest replacement failed.

The grid runs asynchronously. Conversion, contact checks and the atomic registry replacement run on the game thread. The drainage asset's segment and sample caps are independent of grid memory and the modifier library's per-corridor point limit. Provider records use the selected segment's modifier curves and per-point width/depth scales. Height cuts use the natural reference, are clamped before strength and falloff, and cannot add together at joins. See `Documentation/Verification/verify_river_carving.py` for the development PIE checks.

`SampleRiverOffset(Index,T,OffsetMeters,WorldCm,BedDepthMeters,BankWeight)` uses positive offsets to the right. Bed depth is positive down and reaches zero at the channel edge. Weight is one inside the channel and fades over the bank. Cross section and bank curves use the same normalized evaluation as the terrain modifier. The path solver snapshots curves and profiles on the game thread. The cache key includes those values and the refinement settings. See `Documentation/Verification/verify_river_paths.py` for sampling, alignment and cold road regression checks.

### FTerrainSurfaceData

| Field | Type | Meaning |
|---|---|---|
| `ChunkCoordinate` | FIntPoint | Geographical chunk address. |
| `SampleCoordinate` | FVector2D | Fractional position in the logical chunk noise grid. |
| `WorldLocation` | FVector | Original world XY plus calculated elevation. |
| `NoiseValue` | float | Interpolated normalized noise. |
| `Height` | float | Absolute world Z, in cm. |
| `Normal` | FVector | Estimated unit height-field normal. |
| `SlopeDegrees` | float | Inclination in degrees. |
| `SlopePercentage` | float | Grade = rise/run × 100; near-vertical slopes use maximum float. |
| `bHasTerrainType` | bool | Whether classification succeeded. |
| `TerrainType` | FTerrainType | Classification, usable only when the flag is true. |

### FTerrainStreamingSource

| Field | Default | Meaning |
|---|---|---|
| `WorldLocation` | Zero vector | Centre of the region; Z is ignored for XY intersection. |
| `Radius` | 0 | Radius in cm; zero selects the owning chunk. |
| `bRequiresVisual` | false | Request visible geometry. |
| `bRequiresCollision` | false | Request active collision, subject to global collision generation being enabled. |
| `VisualLOD` | 2 | Requested visual detail (0–6). |
| `Priority` | Normal | Low, Normal, High or Critical. Within a priority level, nearer relevant sources win. |

### FTerrainReadinessProgress

| Field | Meaning |
|---|---|
| `RequiredChunks` | Number of chunks intersecting the requested region. |
| `ReadyChunks` | Number satisfying the requested readiness type. |
| `Progress` | ReadyChunks / RequiredChunks, or zero when no chunks are required. |
| `bIsReady` | True when required count is positive and all required chunks are ready. |

### Terrain generation parameters

`FNoiseMapGenerationParameters`: `Seed` controls reproducible octave offsets; `Scale` controls feature size; `Octaves` controls the number of noise layers; `Persistence` controls amplitude decay; `Lacunarity` controls frequency growth; `Offset` shifts the sampling region. `Validate()` clamps supported ranges. Example:

```cpp
FNoiseMapGenerationParameters NoiseParams;
NoiseParams.Seed = 42;
NoiseParams.Scale = 40.f;
NoiseParams.Octaves = 4;
NoiseParams.Persistence = 0.5f;
NoiseParams.Lacunarity = 2.f;
NoiseParams.Validate();
```

`FChunkGenerationParameters` supplies map size, cell size, global scale, height multiplier, height curve, noise settings, draw type, visual LOD, palette, materials and collision settings. `GetScaledCellSize()`, `GetScaledHeightMultiplier()` and `GetChunkWorldSize()` provide derived dimensions. Example: `const double WidthCm = Params.GetChunkWorldSize();`

`FTerrainType` contains a name, normalized upper `HeightThreshold`, and `Color`. `UPWGTerrainPalette::TerrainTypes` supplies the definitions. Classification chooses the smallest threshold greater than or equal to the noise value, falling back to the highest threshold when necessary.

### Manager configuration

| Setting | Purpose |
|---|---|
| `LODSettings` | Distance thresholds and visual LODs. |
| `CollisionDistance` | Camera-driven collision radius. |
| `RetentionDistance` | Camera-driven retention beyond visual range. |
| `CameraStreamingPriority` | Priority of camera-driven generation tasks. |
| `MaxConcurrentNoiseTasks`, `MaxConcurrentMeshTasks`, `MaxConcurrentCollisionTasks` | Limits on outstanding tasks per category, including results awaiting submission. Defaults 4/4/2. |
| `MaxSubmissionsPerFrame` | Maximum applied results per frame (default 2). |
| `SubmissionTimeBudgetMs` | Soft game-thread result submission budget (default 2 ms); zero disables the time limit. |

## 9. Native chunk API

`APWGTerrainChunk` is primarily a manager-owned implementation object. Its C++ queries are useful when the caller already has a current chunk reference. The manager API is recommended for gameplay. In the following examples `Chunk` is a valid, currently assigned actor and `XY` is an `FVector2D` within its geographical bounds.

| Function | Description | Example |
|---|---|---|
| `GetChunkCoordinate()` | Assigned geographical identity. | `auto Coord = Chunk->GetChunkCoordinate();` |
| `GetChunkBounds()` | Axis-aligned XY world bounds. | `FBox2D Bounds = Chunk->GetChunkBounds();` |
| `GetSquaredDistanceToChunk(Position)` | Squared distance to the chunk bounds, zero inside. | `double D2 = Chunk->GetSquaredDistanceToChunk(XY);` |
| `TryWorldToSampleCoordinate(WorldLocation, OutSampleCoordinate)` | Convert world XY to fractional logical samples. | `FVector2D S; Chunk->TryWorldToSampleCoordinate(XY, S);` |
| `TrySampleToWorldCoordinate(SampleCoordinate, OutWorldLocation)` | Reverse sample conversion. | `FVector2D P; Chunk->TrySampleToWorldCoordinate(FVector2D(120, 120), P);` |
| `IsNoiseReady()` | Check generated noise availability. | `bool bReady = Chunk->IsNoiseReady();` |
| `IsVisualReady()` | Check submitted visual geometry. | `bool bReady = Chunk->IsVisualReady();` |
| `IsCollisionReady()` | Check generated and enabled collision. | `bool bReady = Chunk->IsCollisionReady();` |
| `IsReady(ReadinessType)` | Check any readiness category. | `bool bReady = Chunk->IsReady(ETerrainReadinessType::Full);` |
| `IsChunkVisible()` | Check visual component visibility, not geometry readiness. | `bool bVisible = Chunk->IsChunkVisible();` |
| `GetCurrentLOD()` | Last successfully submitted visual mesh LOD. | `int32 LOD = Chunk->GetCurrentLOD();` |
| `GetDesiredLOD()` | Currently requested visual detail. | `int32 LOD = Chunk->GetDesiredLOD();` |
| `GetRequestedLOD()` | LOD of queued or outstanding visual request. | `int32 LOD = Chunk->GetRequestedLOD();` |

The chunk also exposes the same six loaded terrain query signatures as the manager (noise, height, normal, slope, terrain type and combined surface data), restricted to its own logical bounds. Example: `Chunk->TryGetTerrainSurfaceData(XY, Surface);`

Manager-controlled operations are not general gameplay entry points:

| Function | Responsibility / internal usage example |
|---|---|
| `SetChunkParameters(Parameters)` | Reassign configuration and invalidate prior generation requests. `Chunk->SetChunkParameters(Params);` |
| `SetChunkCoordinate(Coordinate)` | Assign geographical identity during acquisition. `Chunk->SetChunkCoordinate(Coord);` |
| `SetGenerationScheduler(Scheduler)` | Inject the scheduler as a weak dependency. `Chunk->SetGenerationScheduler(Scheduler);` |
| `GenerateChunk()` | Request missing noise and appropriate visual generation; BlueprintCallable. `Chunk->GenerateChunk();` |
| `SetChunkVisible(bVisible)` | Change visual visibility. `Chunk->SetChunkVisible(true);` |
| `SetLOD(NewLOD)` | Set desired visual LOD or `INDEX_NONE`. `Chunk->SetLOD(2);` |
| `SetCollisionRequired(bRequired)` | Request or disable collision independently of visual geometry. `Chunk->SetCollisionRequired(true);` |
| `ResetChunk()` | Invalidate outstanding work and clear generated data for pooling. `Chunk->ResetChunk();` |

Do not invoke these mutators on manager-owned chunks from arbitrary gameplay systems: the manager controls their lifecycle and may override those settings on its next update.

## 10. Native noise and evaluation utilities

These are C++ building blocks, not Blueprint nodes. Native computations may be used on workers when supplied with immutable or thread-owned data. UObject operations and access to live actors must remain on the game thread.

### FNoiseMap

```cpp
FNoiseMap Map = FNoiseMap::GenerateNoiseMap(241, 241, NoiseParams, ENoiseNormalizeMode::Global);
```

| Function | Description | Example |
|---|---|---|
| `GenerateNoiseMap(Width, Height, Parameters, NormalizeMode)` | Generate a full padded map; global normalization is default. | See above. |
| `GenerateSamplingWindow(MapWidth, MapHeight, StartSample, Parameters)` | Generate a globally normalized 2 × 2 logical region plus padding, using original map dimensions. | `auto Window = FNoiseMap::GenerateSamplingWindow(241, 241, FIntPoint(10, 20), NoiseParams);` |
| `IsValid()` | Validate dimensions and storage sizes. | `if (Map.IsValid()) { /* sample */ }` |
| `GetWidth()`, `GetHeight()` | Logical dimensions, excluding padding. | `int32 W = Map.GetWidth(), H = Map.GetHeight();` |
| `IsValidCoordinate(X, Y)` | Check logical integer coordinates. | `Map.IsValidCoordinate(0, 0);` |
| `IsValidSampleCoordinate(X, Y)` | Check fractional coordinates including padding. | `Map.IsValidSampleCoordinate(-0.5, 10.0);` |
| `Value(X, Y)` | Read an integer noise sample, including padding. Invalid coordinates return zero. | `float N = Map.Value(10, 20);` |
| `TrySampleValue(X, Y, OutValue)` | Bilinearly interpolate normalized noise. | `float N; Map.TrySampleValue(10.5, 20.25, N);` |
| `GetColor(X, Y)` | Read a logical sample's stored color. | `FColor C = Map.GetColor(10, 20);` |
| `ColorValue(X, Y)` | Return the color's red channel normalized to 0–1, not necessarily the original noise. | `float Red = Map.ColorValue(10, 20);` |
| `GetValues()`, `GetColors()` | Return array copies. Values include padding; colors are logical samples. | `auto Values = Map.GetValues();` |
| `GetValuesRef()`, `GetColorsRef()` | Return const array references without copying. | `const auto& Colors = Map.GetColorsRef();` |
| `GetGenerationParameters()` | Return stored noise generation settings by const reference. | `const auto& P = Map.GetGenerationParameters();` |
| `GenerateColors()` | Rebuild grayscale logical colors. | `Map.GenerateColors();` |
| `GenerateColors(TerrainTypes)` | Classify logical samples into palette colors. | `Map.GenerateColors(Palette->TerrainTypes);` |
| `GenerateTexture(bSRGB = false)` | Create a transient texture from the logical color array on the game thread. | `UTexture2D* T = Map.GenerateTexture(true);` |
| `GenerateNoiseTexture(Width, Height, Parameters)` | Generate a map and immediately create its texture, on the game thread. | `auto* T = FNoiseMap::GenerateNoiseTexture(241, 241, NoiseParams);` |

Do not assume `GetValuesRef().Num() == Width * Height` in the padded implementation. Use logical coordinate accessors to avoid indexing mistakes. Hold generated textures through appropriate UObject references if they must survive garbage collection.

### FPWGTerrainNoiseSampler

```cpp
const FPWGTerrainNoiseSampler Sampler(NoiseParams);
```

| Function | Description | Example |
|---|---|---|
| `IsValid()` | Check sampler initialization. | `if (Sampler.IsValid()) { /* evaluate */ }` |
| `SampleRaw(X, Y, MapWidth, MapHeight)` | Evaluate unnormalized octave noise with configured offsets and map centering. | `float Raw = Sampler.SampleRaw(10, 20, 241, 241);` |
| `SampleNormalized(X, Y, MapWidth, MapHeight)` | Evaluate and globally normalize one integer sample. | `float N = Sampler.SampleNormalized(10, 20, 241, 241);` |
| `NormalizeValue(RawValue)` | Map raw noise into the theoretical global range and clamp to 0–1. | `float N = Sampler.NormalizeValue(Raw);` |

Pass original chunk dimensions and chunk-specific noise offsets when reproducing a generated chunk. Do not pass sampling window dimensions for this purpose.

### FPWGTerrainHeightEvaluator

Examples assume `Map` is a valid padded noise map, `Curve` is an `FRichCurve`, and `CellSize` and `Multiplier` are valid scaled values. Height values are relative to the chunk origin.

| Static function | Description | Example |
|---|---|---|
| `EvaluateHeight(NoiseValue, HeightMultiplier, HeightCurve)` | Evaluate noise × multiplier × curve value (fallback 1 for an empty curve under the expected curve configuration). | `float H = FPWGTerrainHeightEvaluator::EvaluateHeight(0.5f, Multiplier, Curve);` |
| `EvaluateSampleHeight(NoiseMap, X, Y, HeightMultiplier, HeightCurve)` | Transform a known-valid integer noise sample into height. | `float H = FPWGTerrainHeightEvaluator::EvaluateSampleHeight(Map, 10, 20, Multiplier, Curve);` |
| `TrySampleHeight(NoiseMap, X, Y, HeightMultiplier, HeightCurve, OutHeight)` | Evaluate four heights and bilinearly interpolate. | `float H; FPWGTerrainHeightEvaluator::TrySampleHeight(Map, 10.5, 20.25, Multiplier, Curve, H);` |
| `EvaluateSampleNormal(NoiseMap, X, Y, CellSize, HeightMultiplier, HeightCurve)` | Fast central-difference normal at a valid logical integer sample. | `auto N = FPWGTerrainHeightEvaluator::EvaluateSampleNormal(Map, 10, 20, CellSize, Multiplier, Curve);` |
| `TrySampleNormal(NoiseMap, X, Y, CellSize, HeightMultiplier, HeightCurve, OutNormal)` | Validated central-difference normal at a fractional sample. | `FVector N; FPWGTerrainHeightEvaluator::TrySampleNormal(Map, 10.5, 20.25, CellSize, Multiplier, Curve, N);` |
| `CalculateSlopeDegrees(Normal)` | Inclination angle from world up. | `float D = FPWGTerrainHeightEvaluator::CalculateSlopeDegrees(N);` |
| `CalculateSlopePercentage(Normal)` | Grade from a valid upward-facing normal. | `float G = FPWGTerrainHeightEvaluator::CalculateSlopePercentage(N);` |

### FPWGTerrainCoordinateUtility

| Static function | Description | Example |
|---|---|---|
| `TryWorldToSampleCoordinate(WorldLocation, ChunkCenter, CellSize, MapSize, OutSampleCoordinate)` | Convert world XY using explicit geographical context, without an actor. | `FVector2D S; FPWGTerrainCoordinateUtility::TryWorldToSampleCoordinate(XY, Center, 100.0, 241, S);` |
| `TrySampleToWorldCoordinate(SampleCoordinate, ChunkCenter, CellSize, MapSize, OutWorldLocation)` | Convert logical sample position back to world XY. | `FVector2D P; FPWGTerrainCoordinateUtility::TrySampleToWorldCoordinate(S, Center, 100.0, 241, P);` |

### FPWGTerrainTypeEvaluator

| Static function | Description | Example |
|---|---|---|
| `SortTerrainTypes(TerrainTypes)` | Remove invalid thresholds and stably sort ascending for repeated classification. | `FPWGTerrainTypeEvaluator::SortTerrainTypes(Types);` |
| `FindTerrainTypeIndex(NoiseValue, SortedTerrainTypes)` | Classify using a prepared array; returns `INDEX_NONE` on failure. | `int32 I = FPWGTerrainTypeEvaluator::FindTerrainTypeIndex(0.6f, Types);` |
| `TryEvaluateTerrainType(NoiseValue, TerrainTypes, OutTerrainType)` | Classify an unsorted palette in one pass without sorting or copying the array. | `FTerrainType T; FPWGTerrainTypeEvaluator::TryEvaluateTerrainType(0.6f, Types, T);` |

## 11. Blueprint noise utilities

`UPWGNoiseMapFunctionLibrary` provides independent noise and texture generation nodes. These names are based on the earlier uploaded library header and the later color-texture implementation discussed during development; verify the exact current declarations if the library has since changed.

| Function | Exposure | Description / example |
|---|---|---|
| `GenerateNoiseMap(Width, Height, GenerationParameters)` | Callable | Generate standalone noise data. `auto Map = UPWGNoiseMapFunctionLibrary::GenerateNoiseMap(128, 128, NoiseParams);` |
| `GenerateNoiseTexture(Width, Height, GenerationParameters)` | Callable | Generate a standalone grayscale noise texture. `auto* T = UPWGNoiseMapFunctionLibrary::GenerateNoiseTexture(128, 128, NoiseParams);` |
| `GenerateTextureFromNoiseMap(NoiseMap)` | Callable | Create a texture from existing stored colors. `auto* T = UPWGNoiseMapFunctionLibrary::GenerateTextureFromNoiseMap(Map);` |
| `GetNoiseValue(NoiseMap, X, Y)` | Pure | Read an integer noise sample. `float N = UPWGNoiseMapFunctionLibrary::GetNoiseValue(Map, 10, 20);` |
| `GetNoiseColor(NoiseMap, X, Y)` | Pure | Read the stored color. `auto C = UPWGNoiseMapFunctionLibrary::GetNoiseColor(Map, 10, 20);` |
| `IsNoiseMapValid(NoiseMap)` | Pure | Validate noise map data. `bool bValid = UPWGNoiseMapFunctionLibrary::IsNoiseMapValid(Map);` |
| `GetNoiseMapDimensions(NoiseMap, Width, Height)` | Pure | Return logical dimensions. `int32 W, H; UPWGNoiseMapFunctionLibrary::GetNoiseMapDimensions(Map, W, H);` |
| `GenerateTerrainColors(NoiseMap, TerrainPalette)` | Callable | Update stored colors using a palette. `UPWGNoiseMapFunctionLibrary::GenerateTerrainColors(Map, Palette);` |
| `GenerateColoredTextureFromNoiseMap(NoiseMap, TerrainPalette)` | Later native call; verify Blueprint exposure | Generate a palette-colored texture from a map copy. `auto* T = UPWGNoiseMapFunctionLibrary::GenerateColoredTextureFromNoiseMap(Map, Palette);` |

## 12. Usage patterns and limitations

### Choose the correct query

| Requirement | Recommended API |
|---|---|
| Inspect existing terrain | `TryGetTerrainSurfaceData` |
| Obtain only elevation or slope | Individual loaded query |
| Inspect original terrain anywhere | `TryEvaluateOriginalSurfaceData` |
| Inspect modified terrain anywhere | `TryEvaluateProceduralSurfaceData` |
| Use loaded terrain if available, otherwise modified terrain | `TryGetOrEvaluateTerrainSurfaceData` |
| Keep terrain available | Register a streaming source |
| Wait for collision or visual geometry | Request readiness plus a suitable streaming source |
| Exact physical contact | Query the active collision surface after readiness |

### Request physical terrain in a remote area

```cpp
FTerrainStreamingSource Source;
Source.WorldLocation = FVector(300000, 600000, 0);
Source.Radius = 20000.f;
Source.bRequiresCollision = true;
Source.Priority = ETerrainStreamingPriority::High;

FGuid SourceID = TerrainManager->RegisterStreamingSource(Source, this);
if (SourceID.IsValid())
{
    // Bind readiness delegates before registering the observation.
    FGuid RequestID = TerrainManager->RequestAreaReadiness(
        Source.WorldLocation, Source.Radius, ETerrainReadinessType::Collision);
    // Store both IDs for subsequent cleanup.
}
```

### Important limitations

- Height, slope and normals describe the full-resolution height field, not the exact triangulated visual or collision surface. Even LOD 0 may differ between vertices. Classification uses interpolated noise, not the nearest texture pixel.
- Procedural queries assume global normalization and unchanged generation parameters. Local normalization requires an entire normalization region and does not guarantee seamless chunk boundaries. Loaded/procedural parity should be tested at fractional positions, negative coordinates, edges and corners before relying on it.
- Terrain coordinates assume a uniform, axis-aligned, world-origin grid. Arbitrarily rotating, scaling or moving the manager/chunks is not supported by the current conversion logic.
- Strict priorities can starve lower-priority tasks. The time budget is soft; synchronous collision cooking and actor acquisition/recycling can exceed it. No performance measurements are claimed in this reference.
- A streaming source must be updated explicitly to follow a moving owner. Actor ownership controls cleanup, not automatic position tracking. Readiness observations are separate and must be cancelled independently when no longer needed.
- Procedural fallback includes committed height edits immediately. During local regeneration, loaded queries and existing collision use the previous surface until replacement. Check `IsHeightRefreshPending` on a chunk or wait for manager readiness. `GetCurrentLOD` reports its published visual level. Physical traces may differ between grid samples.
- The scheduler, worker task dispatch, cache rebuilding and actor pooling are implementation internals. They are intentionally excluded from the gameplay API reference; their public native methods are not intended as general gameplay entry points.

---
*End of API reference.*

**HY 10** publishes water geometry when a river carving batch succeeds. Enable Generate Water Geometry on the drainage definition and set Max Water Vertices to budget the combined river and lake mesh. Sample River Section returns Water Level Cm in world coordinates. Accepted lake cells use their basin spill elevation. The water material comes from each river or lake definition's Appearance. Clear River Carving clears the published surface. A rejected replacement retains the previous mesh.

**HY 11** groups generated water by appearance asset. Rebuild River Carving after editing a river or lake appearance. Generate Terrain Chunks also refreshes the shared coastal appearance when hydrology is enabled. Foam and wave animation multipliers scale the assigned material instance's authored values. The shared master reads world XY in metres from UV0 and river velocity in metres per second from UV1. CurrentWavelengthMeters and CurrentNormalStrength are instance parameters. Lakes supply zero velocity. Sample River Section continues to return the geometric water elevation.

**HY 12** reads Environment from each river, accepted lake and sea-connected coastal definition. Wet Band Meters gives the full Moisture Strength outside the water footprint. Moisture Reach Meters is the additional falloff. The modifier registry's Sample Environment Mask reports the strongest overlapping wetness. Terrain surface patches consume the same contributions. Enable Suppress Foliage and select tags or leave tags empty for all layers. Foliage Clearance Meters extends beyond the footprint. A foliage definition with Minimum Bank Wetness above zero only generates clumps where the hydrology contribution meets its threshold. Existing biome and slope filters still apply. Max Bank Spans on the drainage asset limits the lake and coast staging budget independently of water rendering. Rebuild River Carving to publish edits.

**HY 13** adds Query Local Water and Analyze Road Water Crossings to the terrain manager. First publish the planning window with Rebuild River Carving. Point queries distinguish dry ground from unavailable coverage. Overlaps report the highest water surface with river, lake, then coast precedence at equal height. Depth is the nonnegative difference from the current procedural terrain height. The velocity is world XY in metres per second. Centerline points must have finite world-space XYZ in cm and positive horizontal leg length. Results report positive-length footprint intersections ordered by horizontal travel distance, merged by contiguous water definition and kind. Minimum clearance is signed road Z minus local water Z across the whole span. The required clearance is the larger of Road Freeboard Meters and the environment's Flood Margin Meters. Roads entirely on dry ground return an empty successful result. Out-of-window and over-budget requests fail without partial results. The index is published independently of visible geometry. Lake and coastal resolution follows the regional grid. Analysis is for the supplied centerline. The caller chooses its design elevation and represents curves with polyline samples.

**HY 14** adds Rapid Intensity, Waterfall Intensity and Confluence Intensity to Sample River Section. Rapid Start Grade and Rapid Full Grade use drop/run. Waterfall Drop Meters and Waterfall Minimum Grade must both be met. Waterfall Face Meters is rounded up to whole path sections. Confluence Mix Meters fades from the junction on immediately adjacent links. The shared master reads whitewater and junction weights from UV2. WhitewaterPatternMeters and ConfluenceFoamScale are material-instance controls. Appearance Foam Strength scales the result. Rebuild River Carving after changing settings. Water elevations remain continuous at segment endpoints. Terrain excavation still respects Maximum Carve Meters.

**HY 15** exposes Capture Hydrology State, Restore Hydrology State and Apply Hydrology Runtime Settings on the manager. Store the captured struct on your game save or use PWG Hydrology Save Game with Unreal Save Game to Slot. Save authored roads and other edits separately with Capture Modifier State. On load, configure the same world seed and persistent library assets, restore authored edits, then submit the hydrology state. A true return accepts the request. Wait for River Carving Pending to clear and inspect River Carving Error for the publication result. Restore may require explicit approval for review-only road contacts. Rejected contacts remain blocked.

Get River Link ID on a ready grid returns the stable global ID of the outgoing river segment. Edit the complete Excluded River Links list, center and enable flag with Apply Hydrology Runtime Settings. Exclusions remove a segment's generated carve, water, masks, foliage suppression and crossing footprint. Other overlapping sources still contribute. The baseline grid continues to describe natural drainage. IDs outside the current window are retained, up to Max Excluded River Links. Clear River Carving removes the publication while retaining settings for the next rebuild. A disabled state switches off automatic publication. Capturing during regeneration returns the last committed result. Restore rejects incompatible schema, world seed, library identity, content revision or drainage input signature. Increment the hydrology library Save Revision when changing saved-world compatibility for referenced profiles. Use durable content assets for cross-session saves.
