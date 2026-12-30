# Procedural World Generation

Procedural World Generation (PWG) is an Unreal Engine plugin for generating and streaming chunk-based terrain. It includes a runtime terrain API, an in-world debug overlay, and an editor monitor for profiling generation and streaming.

## Features

- Seeded terrain generation with configurable noise, height curves, and terrain palettes.
- Chunk streaming with visual levels of detail, collision, and gameplay-controlled streaming sources.
- Independent decorative grass and wildflower layers projected onto the current terrain mesh.
- Blueprint and C++ APIs for terrain readiness, height, slope, and surface queries.
- In-world debug tools and PWG Monitor for frame timing, generation requests, memory, and recording exports.

## Getting started

1. Copy the plugin into your project’s `Plugins/ProceduralWorldGeneration/` directory and build the project from source if prompted.
2. Enable **ProceduralWorldGeneration** in **Edit → Plugins** and restart the editor if prompted. The plugin uses Unreal Engine’s **Procedural Mesh Component** plugin.
3. Enable **Show Plugin Content** in the Content Browser. Open the included `DevelopProceduralWorld` example map, or add `BP_TerrainManager` to your own level.
4. Start Play In Editor to see terrain streaming. Open **Window → PWG Monitor** to inspect performance, or run `pwg.Debug 1` in the gameplay console to enable the overlay in a non-Shipping build.

The runtime and editor modules were built with Unreal Engine 5.8. For native integration, add `ProceduralWorldGeneration` to the consuming module’s dependencies.

## Hydrology (HY 01)

Select **PWG Manager → Hydrology → Hydrology Library**. The development example is `/ProceduralWorldGeneration/Hydrology/DA_PWG_Hydrology`. Duplicate it and any profiles you want to edit independently. Editing a shared reference affects every profile that uses it. **Enable Hydrology** opts into generated river carving. The legacy water plane is unchanged.

- **Generation** sets region span as cells per region × sample spacing in meters. The example uses 125 × 32 m for 4 km regions. A future sampler will use 126 samples along each axis including both boundaries. This asset also stores seed offset, cache budget, prefetch distance and concurrency.
- **Drainage** stores rainfall influence, density, minimum catchment and length, lake area, evaporation, closed basin policy, carving limit and waterfall controls. These settings are inputs for subsequent stages.
- **Rivers** select by normalized flow index, independent of list order. **Select River** clamps finite input to [0,1] and returns the highest qualifying minimum. The supplied Stream, Creek, Main and Large profiles start at 0, 0.2, 0.5 and 0.8. Each uses an editable open carve corridor ID from the manager's modifier library. Width and depth curves are optional multipliers for path refinement.
- **Lakes** use **Select Lake** with meters above sea level. The highest qualifying lower bound wins. The lowest profile also covers elevations below its threshold. The example switches from Lowland to Mountain at 60 m. Selection thresholds do not set a lake's waterline.
- **Ocean** references a separate water definition. The existing generation water level remains in Unreal centimeters relative to the chunk origin. Profile dimensions use meters and speeds use meters per second.
- **Appearance** supplies material, shallow and deep colors, foam and animation scale. **Environment** controls wet bands, moisture reach, strength and a future flood margin. Water Type is an extensible classification such as Freshwater. Construction and crossing rules belong to the game.

To add a river, duplicate a river definition, give it a unique **Water ID** and **Minimum Flow**, and add it to **Rivers**. Keep the zero threshold. Call **Validate Hydrology** on the library with the manager's **Modifier Library** and inspect the errors. **Find Water Definition** resolves stable IDs across rivers, lakes and ocean. These are profile IDs, separate from future generated water body IDs. Selection works without loaded terrain. It does not compute flow or elevation.

### Regional sampling (HY 02)

Explicit preview queries work with **Enable Hydrology** off. With the switch off, Generate Terrain Chunks clears procedural channels. The grid captures original terrain and regional climate before roads, channel carving or local moisture masks. The generation asset's seed offset seeds path meander. Sampling retains the terrain and climate seeds so its heights match the ground before edits.

1. Call **Locate Hydrology Region** with world XY in cm. Regions start at the world origin, grow along +X and +Y and use floor division. Each region owns its minimum edges. The adjacent region owns an exact maximum edge.
2. Call **Request Hydrology Grid** on the manager. Keep the returned object in a Blueprint variable. Check the error string on a null result. Concurrent work and active sample storage are limited by **Max Concurrent Regions** and **Cache Budget MiB**. The budget reserves node arrays, drainage results and solver scratch arrays, excluding allocator overhead and worker snapshots.
3. Poll **Get Grid State** on subsequent frames. Only Ready handles expose samples. **Read Grid Node** accepts indices from 0 through Cells Per Region inclusive. Both regions store the shared boundary at identical global coordinates. **Sample Grid** returns a bilinear estimate inside the inclusive bounds.
4. Use **Sample Natural Hydrology** for a direct, full terrain resolution baseline at arbitrary XY. Altitude is in meters relative to **Sea Level Cm**. Temperature, precipitation and moisture are normalized. Use the existing modified terrain queries for the actual road grade.
5. Call **Cancel Grid** to release an old result or stop pending work. A worker finishing its row may briefly hold its reservation. Existing grids remain snapshots after settings change. Request new handles when changing the world or generation parameters. This stage does not prefetch or retain a shared regional cache.

The default 125 cells at 32 m produce 126 × 126 nodes (254,016 bytes of sample data). [PIE verification](Documentation/Verification/verify_hydrology_grid.py) uses the TM 12 road and checks boundaries, unloaded terrain and regeneration after grading.

### Regional drainage (HY 03)

Open **DA_HYD_Drainage** or assign your own Drainage asset in the hydrology library. Request a fresh grid after edits. An unassigned asset or disabled **Compute Drainage** gives a sampling-only grid.

- **Allow Diagonal Flow** selects eight neighbors instead of four. Each cell follows the steepest downhill grade using actual step distance. Exact ties prefer east, north, west, south, then NE, NW, SW, SE.
- **Route Flats** connects equal-height cells to the nearest downhill step within the region. An enclosed flat has one local sink. Disable to leave each cell without a drop as its own sink.
- **Rainfall Influence** blends uniform input (0) toward local precipitation (1). **Runoff Coefficient** and **Evaporation** control how much reaches the drainage network. Catchment area always counts all upstream cells, including the cell itself.
- A cell qualifies as a potential channel when accumulated runoff-weighted area times **River Density** reaches **Minimum Catchment Km2**. This marks candidates only.

Once Ready, use **Read Drainage Cell** and **Get Drainage Summary**. A default grid owns 125 × 125 cells. Use the lower X/Y node for each cell. Follow Downstream Step to the next cell, or group by region and Watershed Outlet. A Region Exit points one step outside the grid. A Sink stays in place. For cross-region flow, request a connected grid. Keep natural flow separate from road grading when evaluating future crossings.

### Basins, lakes and spill points (HY 04)

On **DA_HYD_Drainage**, enable **Compute Drainage** and **Compute Basins**, then request a new grid. The original drainage remains available. Basin analysis finds the lowest level at which each depression could overflow to the regional exterior. It uses the same four or eight neighbors as drainage and routes across the filled surface even when raw flat routing is off.

1. Choose **Minimum Lake Area M2** and **Minimum Lake Depth Meters**. The latter tests the deepest point. Each default 32 m cell covers 1,024 m², so the example 500 m² minimum permits a single cell. Raise the area threshold above one cell to exclude those ponds.
2. Add lake definitions to the library. **Minimum Elevation Meters** selects a profile using the spill elevation relative to sea level. **Maximum Depth Meters** rejects basins deeper than the selected profile permits. Small, shallow, overdeep or unprofiled depressions still pass flow through their spill points.
3. For an enclosed lake, disable **Allow Outlets** on its profile and enable **Allow Closed Basins** on the drainage asset. Disabling **Allow Closed Basins** forces overflow globally. The potential spill remains queryable in either case.
4. Once Ready, use **Get Basin Summary**, **Read Basin** and **Read Basin Cell**. An empty Lake ID indicates a depression without a lake profile. Use the basin cell's Flow for accumulation after overflow. Sea-connected cells and closed lakes terminate flow.

This models potential coverage at spill capacity. It does not simulate filling over time, change terrain or render water. Results depend on the outside sample ring of the selected window. For future roads, compare the edited road elevation with the natural spill surface and check the lake ID or sea flag before treating a location as water.

### Regional river network (HY 05)

Enable **Compute Drainage**, **Compute Basins** and **Compute River Network** on the drainage asset and assign river definitions in the library. Request a fresh grid after edits. The worker snapshots these inputs and builds a directed network from the resolved flow.

- **Minimum Catchment Km2** and **River Density** select potential channel cells. A path qualifies if its distance to a lake, sea or regional exit reaches **Minimum River Length Meters**. Diagonal steps use their true lengths. Tributaries share the downstream path, which counts once in total network length.
- Each segment uses its own runoff area divided by **Full Flow Runoff Km2**, capped at one. This scale is independent of request order and other regions. The highest qualifying **Minimum Flow** selects a river profile. Include a profile at zero.
- Lakes terminate incoming paths. Eligible open lakes can begin a separate path at their spill link. Closed lakes never emit channels. Unclassified depressions pass resolved flow through.
- Once Ready, use **Get River Network Summary** and **Read River Segment**. **Find River Segment** looks up the outgoing segment for a local cell. Start at an upstream count of zero and follow **Downstream Index** until -1. Counts above one mark confluences. Use **End Type** to distinguish lake mouths, sea mouths and provisional region exits.

These are regional grid paths. Short paths at the edge can be filtered at the outer window boundary. Geometry, channel carving and road crossing decisions are separate stages. Use the natural paths for future crossing analysis.

### Regional connections and cache (HY 06)

1. Call **Request Connected Hydrology Grid** on the manager with a fixed **Center Region** for the planning area. **Prefetch Rings** on the generation asset sets how many surrounding regions to solve. Zero is a single region. One gives 3 × 3 regions, or 12 × 12 km with the example settings. This is an explicit request independent of camera or terrain streaming.
2. Keep the handle and wait for Ready. Use **Region To Grid Cell** to translate a region and its local cell into coordinates for the existing flow, lake and river queries. **Grid To Region Cell** translates back. **Region** is the lower corner region, **Region Stride** is the original width, and **Cells Per Region** on this handle is the full grid width.
3. Trace flow and river indices directly through internal seams. Use one window for all related road crossings. A different center or radius changes the available upstream catchment. Flow leaving the outer edge is provisional. Independent overlapping windows do not exchange runoff.
4. **Max Cached Grids** limits retained jobs per manager. Zero disables reuse. **Cache Hit** indicates a shared pending or completed job. **Cancel Grid** releases one reader. **Clear Hydrology Cache** releases retained entries while other readers remain valid. Settings affecting the solve are captured automatically on each request. Road and foundation edits leave the natural cache valid.

**Max Concurrent Regions** counts simultaneous jobs, including one job for a connected request. Memory grows with the square of the window width. The cache evicts unused entries under budget pressure. Release handles after use. The original **Request Hydrology Grid** remains a single-region query.

### Hydrology Atlas (HY 07)

Open **Window → PWG Hydrology Atlas**, or enter `pwg.HydrologyAtlas` in the editor console. Select one manager if the editor world contains several. Enter center region X and Y and click **Refresh** after editing inputs. The manager's generation asset controls spacing, region width, surrounding rings and cache reuse. The atlas reads the editor world and never generates terrain chunks or moves the camera.

- **Rivers** shows the resolved network. Use **Next source**, **Next join**, **Next mouth** and **Next crossing** to pin river features in stable segment order. A crossing is a river link through an internal region seam. This is separate from future road crossing analysis.
- **Lakes** shows sea connectivity, potential lake depth and unclassified depressions. **Next spill** visits lake spill points, including hypothetical spills on closed lakes.
- **Runoff** uses a logarithmic scale. **Watersheds** colors cells by their terminal coordinates. **Direction** shows compass directions and sinks. Zoom in for white tips on downstream steps.
- **Raw flow** switches the diagnostic layers and orange trace to the original drainage before basin resolution. Rivers and lakes always show the resolved data. **Seams** and **Markers** control overlays.
- Hover a cell for its address, elevation, accumulation and feature details. Click to pin the full downstream flow path. The path can cross a lake along resolved drainage even though the incoming river ends there. Scroll to zoom around a cell or use the zoom buttons around the pin. **Fit** restores the whole window and **Clear pin** resumes hover.
- World Z includes the sea reference. Loaded Z and slope come from the current terrain when available. They can reflect local edits independently of the natural grid. Spill height is relative to sea level. The inspector reports potential storage and runoff area, not simulated water levels or discharge.

### Refined river paths and cross sections (HY 08)

Enable **Refine River Paths** on the drainage asset. It requires the resolved river network. Open **Window → PWG Hydrology Atlas** and use **Refined** in the Rivers view to compare centerlines with grid links. Pin a river cell or use the feature buttons to inspect the segment midpoint dimensions. Pins and downstream traces still follow grid ownership. The map exaggerates thin channels for visibility.

- **Section Spacing Meters** bounds the distance between recommended samples. **Bend Handle Fraction** adjusts how far tangent handles extend along a bend.
- **Meander Amplitude Cells** controls the maximum lateral movement before applying each profile's **Meander Strength**. **Meander Scale Meters** sets the scale of the world-space noise. The terrain seed and the generation asset's **Seed Offset** seed that field. Use zero amplitude for smoothing without lateral displacement.
- Each river definition supplies width, depth, bank width per side and speed. **Width By Flow** and **Depth By Flow** are optional positive multiplier curves evaluated at normalized flow. Unassigned curves use 1. **Maximum Carve Meters** caps the resulting center depth. Width and depth transition toward the downstream profile.
- Each **Channel Modifier ID** resolves to an open carve definition in the manager's modifier library. Its flat core, cross section and edge falloff shape the bed and bank influence. These are geometry queries. They do not register modifiers or change the ground.

Request a fresh grid after editing profiles. **Get River Path Info** reports approximate length and interval count. Use **Sample River Section** at T = k / intervals, including both endpoints. **Sample River Offset** returns world XY, bed depth below the reference surface and bank weight at a signed lateral distance. The right side is positive when looking downstream. Use outer bank positions for future road clearance checks. Absolute water elevation and actual crossing decisions are later stages.

### Procedural river carving (HY 09)

1. Assign the manager's modifier, surface and hydrology libraries. Enable drainage, basins, river network and path refinement. Each river profile must reference a valid open carve corridor. The included RiverChannel uses Path Elevation and the RiverGravel surface.
2. On the manager enable **Enable Hydrology** and set **Carving Center Region**. Use the same center as the Hydrology Atlas. Prefetch Rings controls the fixed area. Only river links are carved. Lake basins and outer-window continuation are separate concerns.
3. Click **Rebuild River Carving** or **Generate Terrain Chunks**. The first preserves existing chunks and refreshes affected areas. Generation also starts the provider at Begin Play. Check **River Carving Pending**, **River Carving Error** and **Get River Carving Count**. A finished request means registry publication has completed. Wait for terrain and collision refresh before physics tests.
4. Use **Clear River Carving** to cancel and remove just this provider. Disable hydrology to keep the next terrain generation from recreating it.

Point width and depth follow refined sections. Path Elevation interpolates resolved surface elevations relative to the sea reference. Exits hold the last known elevation. Existing Ground applies relative cuts. The modifier supplies core shape, falloff, strength, LOD, collision and masks. **Maximum Carve Meters** caps excavation from the original terrain. Surface and foliage behavior use the existing modifier definition. No water mesh is generated. Coarse terrain sampling can miss narrow channels.

**Max Carving Segments** and **Max Carving Points** bound each complete batch. A failed replacement retains the previous channels. Generated entries are transient, use stable global cell IDs and share the spatial registry with authored terrain edits. Existing reject rules prevent publication. Review contacts require an explicit approved call to **Request River Carving**. Grant approval only after reviewing the overlapping edits. The generated bed limits road fill at a crossing. Construction and bridge policy remain game decisions.

## Terrain modifiers (TM 01–12)

Select **PWG Manager → Terrain Modifiers → Modifier Library**. The development example uses `TerrainModifiers/DA_PWG_Modifiers`. A manager may leave the slot empty. Preparing data does not register an edit.

1. Duplicate a **PWG Modifier Definition** and edit its **Profile**. Foundation, DirtRoad, RiverChannel and Clearing demonstrate independent settings. Their values are examples. A blank Surface Id keeps the underlying surface. For foliage suppression an empty tag filter means all decorative layers.
2. In a **PWG Modifier Library**, add the definition under a stable name. Several keys can share an asset. Duplicate the definitions too if you need an independent copy. Use **Settings** for spline approximation tolerance, maximum segment length and point budget. Distances are centimetres and angles are degrees.
3. Use **Resolve Modifier** for lookup or **Prepare Modifier** on the library with a **PWG Modifier Request**. Supply the definition name, an optional owner GUID and world-space points. A closed polygon takes at least three ordered points without repeating the first. An open corridor needs at least two with per-point width and depth multipliers. Circle and box take a centre point. Width is the full width or diameter. Explicit Height is an absolute world Z.
4. Branch on success. A failure returns a cleared record and an error. On success retain the returned modifier GUID for subsequent edits. An invalid input GUID requests a fresh one. A record copies the profile, revision, request, sampling settings and both optional float curves on the game thread. Editing the definition later does not change that snapshot. Increment the revision when changing a preset's meaning.

Use Content Browser asset validation to check definitions and libraries. **Persistent** includes a committed edit in captures. **Remove With Owner** independently opts it into group removal.

### Sampling a footprint or path

1. Get **Modifier Library** from the manager. Make a **PWG Modifier Request** with Definition Id set to `Foundation`, `Clearing`, `DirtRoad` or `RiverChannel`. Use **Prepare Spline Modifier** with a Spline Component. The input points are replaced in the copy. A closed component supplies a polygon and an open one supplies a corridor. Use **Prepare Modifier** directly for already sampled world points, circles or boxes.
2. Keep the successful record and use **Sample Modifier** with world XY in cm. Prepare again after moving the component or changing the profile. A failed preparation clears the output and returns an error. Sampling a valid record outside its influence still succeeds. Check **Inside** or **Influence** separately.
3. Tune **Settings** on the library. Spline Tolerance bounds handle deviation from each chord in world space. Max Segment Length limits 3D chord length. Max Points rejects excessive detail without truncation. Use Spline Point Scale opts corridors into linear interpolation between control point Y (width) and Z (depth) multipliers. Component transforms affect positions. Profile dimensions are world cm. Constant segments and self-intersecting or degenerate polygons are rejected. Use a single simple outline without holes.

**Signed Distance** is negative inside, zero at the boundary and positive outside. Positive Boundary Offset expands the shape. A box uses local X for length, Y for width and yaw in degrees. Corridors sweep linearly varying discs with round ends. Distance uses the minimum segment field, so negative magnitudes within overlapping sweeps are not exact distances to the union boundary. At path crossings the closest centreline segment supplies the path attributes, with the first segment winning ties.

**Falloff** stays at one inside. Outside, distance divided by Blend Distance drives Edge Falloff. Zero blend gives a hard edge. **Influence** multiplies height falloff by Strength. Height uses Blend Distance unless the corridor overrides it. **Across** uses the nearest XY path position and local half-width. **Section Depth** multiplies Depth, local depth scale and Cross Section. Both curves use normalized inputs, fixed endpoints (1 at input 0 and 0 at input 1), clamped output and an inverse smoothstep default. Path Position includes interpolated Z. Distance Along Path measures horizontal distance. No height or foliage changes are applied.

### Registering modifiers

The manager's **Modifier Registry** component owns game-thread records independently of the chunk pool. It has no tick. Registration is in memory only.

1. Prepare a request directly or take **Request** from the result of **Prepare Spline Modifier**. Keep the same GUID for preview and submission. A blank GUID generates a fresh ID on every preparation.
2. Call **Preview Modifier** on the component. Set **Update** for an existing ID. Inspect **Error**, **Policy**, **Blocked By**, **Review With** and **Possible Contacts**. Preview never changes the registry.
3. Use **Register Modifier** for a new ID or **Update Modifier** to move or replace a stored record. Both recheck against current presets and rules. **Approve Review** accepts all review contacts found at submission time, including any new ones. It cannot override a rejection. Check the return value before accepting the decision ID. A failed replacement leaves the old record indexed.
4. **Get Modifier** returns a copy. **Get Modifiers In Area** accepts world XY minimum and maximum corners in cm and returns conservative bounds hits including the blend and foliage margins. **Get Modifiers At Point** tests geometry, optionally including margins. Both order IDs by ascending layer, priority and GUID. **Get Modifier Revision** changes on successful edits, independently of the preset revision.
5. **Remove Modifier** removes one entry. Call **Remove Modifiers For Owner** with a valid owner GUID during demolition to release matching entries that have **Remove With Owner** enabled. End Play clears all records.

**DA_PWG_Modifiers → Registry** controls cell size, maximum cells, contact tolerance, sample budget and interaction pairs. Grid changes take effect on the next successful add or update. Large bounds use an overflow list. Queries covering too many cells scan registered records. Existing entries keep their prepared profiles when presets change. Update each entry to refresh it.

**Policy order** is symmetric. Blocked gameplay tags reject first. A matching unordered pair of definition names overrides profile defaults. Otherwise Reject wins over Require Review, which wins over Allow. Empty or duplicate pairs fail validation. Overlap checks use the offset core shapes without blend or foliage margins. Touching edges count. The adaptive search conservatively reports unresolved contacts at the tolerance or sample limit under **Possible Contacts**. Decrease tolerance or raise the sample limit when very narrow gaps matter. Allow pairs need no contact test.

### Preview and validate a footprint

Any **Flatten** definition supports site checks. PWG receives world points and optional IDs. The caller owns the object, preview visuals, construction rules and approval UI.

1. For a closed spline use **Prepare Spline Modifier**, then pass the returned **Request** to **Preview Modifier** on **Modifier Registry**. Reuse this request when submitting. For a move, use the existing modifier ID and enable **Update**.
2. Break the returned **PWG Modifier Decision**, then break **Foundation**. Use **Target Height** for the intended world Z in cm including Height Offset. **Full Strength** indicates whether the core aims for the full plane. Lower strengths blend toward that plane. **Max Cut** and **Max Fill** measure the full correction needed.
3. Use **Policy** for the overall decision. A site with valid measurements may still have conflicting overlaps. Display **Issues** for terrain failures and **Steepest Location** to highlight the worst sampled slope. Missing terrain, no interior samples or an invalid target prevent placement. Other operations return an empty Foundation report.
4. Configure **Profile → Limits** on each definition. Slope uses the steepest sampled normal in degrees. Earthwork checks height range, cut and fill separately. Equality passes. Unless **Allow Underwater** is enabled, both sampled terrain and target must be at or above the manager's water level. **Register Modifier** and **Update Modifier** repeat the checks. Review approval cannot bypass failed limits.

Preview samples procedural terrain including current edits, excluding the previous version of the request. It works without loaded chunks. **Height Samples Per Axis** sets the interior grid, plus up to four additional probes per division along the outline or path. The grid excludes points outside the offset core. Increase the resolution for narrow or irregular sites. Sampled limits can miss sub-grid features. Recheck when the footprint or registry changes, rather than continuously querying an unchanged site.

### Runtime height edits

Register, update or remove a request on the manager's registry. Edit the definition before registration or resubmit to refresh a stored profile. Generation snapshots the overlapping records in registry order. Strength and edge falloff blend each target into the current height.

- Flatten uses a single world elevation for the entire footprint. Choose explicit height, sampled low or high, average or balanced cut and fill. The latter two use the same equal-area mean. The library's Height Samples Per Axis controls the interior grid. Extremes also include supplementary probes.
- Raise and Lower add or subtract depth. Grade follows the interpolated path Z or an explicit elevation. Carve only cuts, using the section depth below the path, explicit elevation or current ground. Smooth averages nine original heights spaced by Smooth Radius Cells. Height Offset adjusts the target in world units.
- Full Resolution Collision defaults on for affected chunks. Disable it for cheaper, coarser collision where narrow features are unnecessary. This does not increase render resolution or enable collision outside the collision range.

### Local regeneration and LODs

Adding, moving and removing a height edit queues the old and new footprints plus their blends and one sample of normal padding. The manager reuses cached source noise, discards superseded requests and prepares replacement heights, visible mesh, surface grid and required collision while the previous terrain remains active. A recycled chunk discards staged data and captures current edits on its next generation.

- **Profile → Height → Max Visual LOD** caps the coarsest visible LOD on each affected chunk. Choose 0 for full resolution or 6 to follow the normal distance settings. The smallest cap wins on overlap. A cap cannot force a hidden chunk into view. Narrow paths can require more detail than large areas. **Full Resolution Collision** is independent. The sample Foundation preset uses 0. DirtRoad, RiverChannel and Clearing use 6.
- **Is Height Refresh Pending** on a terrain chunk reports whether a replacement is underway. **Get Current LOD** returns the published visual level, or -1 without a mesh. Wait for terrain readiness before placing objects on the new collision. Loaded queries continue to report the published terrain during refresh. Procedural queries include committed changes immediately.
- The manager uses the existing noise, mesh and collision task limits. **Max Submissions Per Frame** limits completed results and also limits replacement chunks when collision scheduling is disabled. With scheduling enabled, ready groups use the separate publication limit. Connected neighbors publish as one group to preserve seams. Large groups can exceed that budget and temporarily retain both sets of data.

#### Asynchronous terrain collision

**Chunk Generation Parameters → Collision → Async Collision Cooking** defaults on in game and PIE. Disable before generation to use synchronous cooking. Editor previews remain synchronous. **Max Concurrent Collision Tasks** limits scheduled collision jobs through cook completion. Start with the existing budget and measure before raising it. More concurrent work can increase temporary memory use.

New chunks report collision readiness after activation. For live edits, the previous collision stays active while the replacement cooks on a spare component. Connected edits publish together after all required meshes and bodies are ready. **Is Collision Cooking** reports an in-flight physics cook. A finished body can still be waiting for neighboring chunks. Superseded cooks are discarded. Failed cooks retry synchronously on the spare component. This preserves the configured collision detail for grading and carving.

The profiler's **CollisionCooking** scope measures game-thread staging and submission in asynchronous mode. Worker time is excluded. Compare edit-to-publication latency and frame intervals separately. Run `Documentation/Verification/verify_collision_cooking.py` in fresh development PIE using the TM 12 map and settings. The test reuses `TM_12.json` and expects a workload long enough to observe an active cook across frames.

#### Localized collision updates

**Chunk Generation Parameters → Collision → Collision Tiles Per Axis** controls the full-resolution asynchronous layout. Set it before generation. The default 3 creates nine bodies per detailed chunk. Use 1 for whole-chunk CO 01 behavior. The maximum is 8. Coarse collision, synchronous cooking, editor previews and grids too small to fill all tiles use one body.

PWG partitions original faces by their UV centroids on a worker, preserving winding and shared border positions. It compares each tile's exact positions and indices against the published section. Only changed bodies cook and switch, including both sides of any changed seam. This works for overlapping edits, removals and changed corridor paths without type-specific bounds. The manager still generates the chunk mesh and checks all tiles. This optimization limits physics cooking and replacement.

Use **Get Collision Tile Count** and **Get Last Collision Tiles Cooked** on the chunk to inspect the last publication. CollisionMesh is the first body. Use the manager's collision readiness and world traces for the complete ground. Increasing the grid adds components, duplicated border vertices and first-load work. Each chunk cooks tiles sequentially within one scheduler slot. A layout change, including the first transition to detailed terrain, rebuilds all bodies. See [CO 02 verification](Documentation/Verification/CO_02.md).

#### Collision replacement scheduling

**Terrain → Generation → Collision Scheduling** on the manager controls asynchronous tile starts and publication of ready ground in game worlds. These Blueprint settings apply on the next terrain update. Disabling **Schedule Collision Replacements** drains previously queued work and returns new cooks to immediate CO 02 callbacks. Editor previews remain synchronous.

| Setting | Default | Effect |
| --- | ---: | --- |
| Max Collision Tile Starts Per Frame | 2 | Includes first tiles and continuations. Max Concurrent Collision Tasks separately caps outstanding chunk jobs. |
| Max Collision Publications Per Frame | 2 | One new chunk or one connected terrain edit, including its visuals and any changed collision, counts as one publication. |
| Collision Scheduling Budget Ms | 2 | Soft game-thread time for starts and publications combined. Zero removes the time limit. Each nonempty queue may run once even after an overrun. |
| Collision Promotion Frames | 8 | Oldest waiting work takes precedence after this many frames. Zero disables promotion. |

Each queue uses the current streaming source tier and distance. A connected group's highest priority member determines its rank. The wait clock starts when work becomes eligible, including a new wait for each tile. A connected edit stays on its previous ground until all required neighbors can switch together. Long corridors can exceed the soft budget. Mesh generation, worker execution and the existing result submission budget are separate.

Inspect **Collision Tile Starts This Frame**, **Collision Publications This Frame** and **Deferred Collision Work** on the running manager. Deferred counts queued tiles, initial bodies waiting to publish and ready groups held by the limits. It excludes in-flight workers and incomplete groups. See [CO 03 verification](Documentation/Verification/CO_03.md).

#### Collision profiling and validation

The [CO 04 report](Documentation/Verification/CO_04.md) compares synchronous, whole async, tiled async and scheduled tiled collision. Configure [CO_04.json](Documentation/Verification/CO_04.json) and the shared TM 12 workload, run the PIE harness, then summarize the matching Unreal CSV captures. Use serial edit latency, game-thread submission cost and sampled collision buffers together. The game-thread cook scope excludes async Chaos worker time.

Regular streaming can unload chunks and disable collision outside its range. Grid interpolation can differ slightly from triangle traces between vertices.

### Foliage suppression

1. On a modifier definition, enable **Profile → Foliage → Suppress Foliage**. Set **Clearance** in cm for extra space around the offset outline. A clump is excluded when its centre lies inside or within that clearance, including the boundary. Set clearance to account for leaves and wind beyond a clump's centre. Height blend distance and strength do not affect this test.
2. Leave **Foliage Tags** empty to clear all PWG decorative layers, including untagged ones. To select a subset, assign tags under **Terrain Modifiers → Foliage Tags** on the foliage definitions. The modifier matches any listed tag, including descendants. The sample grass uses `PWG.Foliage.Grass`. The two wildflower layers use children of `PWG.Foliage.Flowers`. Select the parent to clear both flowers while preserving grass. Add your own gameplay tags for new layers.
3. Use **Clearing** for foliage-only polygons. **Foundation**, **DirtRoad** and **RiverChannel** also clear foliage. Use the same registry workflow as for height edits. Preview leaves instances intact. **Is Foliage Suppressed** on the registry accepts world XY and a foliage definition and works on unloaded ground. This reports exclusion only, independent of slope, density or biome eligibility.

Registration removes existing covered clumps from all distance bands. Subsequent builds capture the active footprints, so streaming or LOD changes cannot replant them. A move, removal or change of filter rebuilds affected layers using their original seeds and all remaining footprints. Restoration in Play follows the grass submission budget and any pending terrain refresh. A changed terrain mesh, biome or definition can also affect the resulting pattern. Update an existing request to refresh its stored modifier settings. Regenerate after editing foliage definitions.

Only PWG decorative instances are affected. Game-owned resources, construction and removal decisions remain with the caller.

#### Collision regression check in Play

In DevelopProceduralWorld, use a temporary copy of Foundation with slope and earthwork checks disabled for this physics test. Place it across the seam at X = 12000 cm, Y = 0, extending 900 cm either side of the seam and 700 cm along it. Once both chunks have cooked collision, trace vertically on Visibility at X = 11800, 12000 and 12200. Each terrain hit should match the registered foundation elevation, loaded height and procedural height within 0.1 cm. Repeat at the opposite seam after moving the request to X = -12000. Check that removal restores original heights on both sides.

This check exercises the physics cache. Comparing procedural mesh vertices alone cannot catch reuse of another chunk's cooked triangles. The PWG collision component includes positions and topology in the Unreal mesh ID.

### Surface and environment masks

Use any modifier definition with the universal terrain material. The sample Foundation and DirtRoad paint **PackedEarth**. RiverChannel paints **RiverGravel** and supplies a wet bank. Clearing keeps the original ground.

1. Choose **Profile → Surface → Surface Id** from the manager's surface library. Build the texture arrays after adding a recipe. A nonzero coverage with an unknown or unbuilt key rejects the request. **None** preserves the ground texture. **Surface Coverage** sets the opacity inside the footprint.
2. Set **Wetness**, **Snow Suppression** and **Rock Suppression** independently from 0 to 1. **Wetness Reach** is the distance in cm over which the wet bank fades outside the offset shape. Zero inherits **Blend Distance**. The other masks and the surface use Blend Distance. All use the definition's Edge Falloff. Height Strength and foliage clearance are independent. Set height operation to None and disable foliage suppression for a purely visual request.
3. **Surface Blend → Mask Cells Per Chunk** on the manager sets the resolution for all edited chunks. The default 480 divisions give 50 cm spacing on a 240 m chunk. Regenerate after changing resolution or library settings. Update registered requests after editing their definitions.

The registry applies surface opacity in increasing layer, priority and ID order. The strongest two distinct painted recipes per sample share the total painted weight. The universal material merges them with the biome mix by recipe ID before applying the existing contributor limit. Very narrow features can fall between mask samples. Edited chunks retain a cropped rectangular grid at 16 bytes per sample, plus the corresponding GPU texture area and row padding. Widely separated edits in one chunk can enlarge this rectangle.

**Sample Surface Blend** returns the published, normalized blend at world XY. **Sample Environment Mask** on the registry returns exact committed modifier values, including outside loaded terrain. Environmental masks take the maximum influence per channel. The shader combines local wetness with rainfall, the existing elevation bank and **Set Wetness Field** by maximum before applying surface response. Snow and rock suppression reduce their respective material layers. These are visual controls. They do not change climate, water levels, flow, collision or foundation water checks. Surface-only updates reuse existing collision where available.

### Grading and carving

Select an **Open Corridor** definition in the modifier library. Supply points in world centimetres or use **Prepare Spline Modifier** with an open spline. Set each point's Z deliberately. PWG interpolates linearly between sampled points, so add points to represent vertical curves. Width Scale and Depth Scale vary along the path.

The sample assets in **TerrainModifiers** are editable starting points. **DA_TM_DirtRoad** has a 6 cm crown, 10% flat centre and 3 m shoulder. It limits grade to 12 degrees, cut and fill to 1.5 m each and cross-section relief to 2 m. **DA_TM_RiverChannel** keeps 35% of the width at full depth and blends out over 4.5 m. Author points upstream to downstream. The preset allows level spans but rejects a rise in either the reference or designed bed. Disable Require Downhill for unconstrained carving.

- **Grade** can cut or fill. Use **Path Elevation** for a sloping path or **Explicit** for a constant elevation. Height Offset shifts the centre. Under **Profile → Corridor**, positive Crown Height lowers both edges by that many cm. Negative values raise the edges.
- **Carve** only cuts. Use **Path Elevation** for a designed bank elevation, **Explicit** for a fixed datum or **Existing Ground** for a trench relative to the input terrain. Depth times Depth Scale gives the full centre cut below that datum before Strength. A hollow already below the target stays intact.
- **Flat Core Fraction** sets the fraction of half-width held level at the centre. The Cross Section curve shapes the remainder from centre value 1 to edge value 0. **Override Height Blend** lets the terrain return to existing ground over Height Blend Distance outside the edge. Paint, wet banks and foliage retain their own distances.
- **Evaluate Corridor Height** takes a prepared record, XY and input ground Z and returns the isolated result plus the path direction, signed path grade (positive uphill), section depth and crown offset. Use the manager's surface queries for combined edits.

Call **Preview Modifier** and read **Decision → Corridor**. Slope checks use the reference line in degrees. Grades can reject edges below the manager water level. **Require Downhill** on a Path Elevation carve compares each segment's reference and designed centre bed against Minimum Fall Percent in point order. Positive fall means downhill. Zero permits level sections. The first failing segment is zero-based. This check describes the design. Untouched hollows, partial strength and other modifiers can change actual drainage. Water, flow routing and road gameplay remain separate.

Enable **Check Earthwork** for sampled cut, fill and ground height range across each section. The library controls Corridor Sample Spacing, Samples Per Side and Max Corridor Stations. Each control point is included. Exceeding the station budget rejects the request. These samples cover the core, exclude the previous version of the same edit and can miss terrain between probes. They do not measure shoulder volumes. Registration and updates repeat validation even after overlap approval. A rejected update preserves the existing edit.

### Persistence and removal

The game chooses when to save, the slot and the stable owner GUIDs. Each terrain manager has its own registry. Use a separate state per manager and match it to the correct world in the game save.

1. Call **Capture Modifier State** on the registry before End Play. Check that Schema Version is nonzero before writing. Store the returned **PWG Modifier State** in your SaveGame, or use **Create Save Game Object → PWG Modifier Save Game**, set its **State** and call **Save Game to Slot**. Check the write result.
2. On load configure the manager's world seed, libraries and surface recipes first. Regenerate any transient corridors to retain. Load the slot, check the cast, and pass **State** to **Restore Modifier State**. Do not separately register the same saved edits from actor construction.
3. Inspect **Success**, **Error**, **Failed Id** and **Conflict Id**. Success replaces the persistent set, including when a valid save contains zero edits. **Keep Transient** defaults on. Turn it off to replace the entire registry. A review contact with a retained edit needs explicit **Approve Transient Reviews**. This approves all such reviews in that call. Hard blocks always fail. A failure leaves live edits and revision intact. After success, wait for pending height refreshes before tracing collision.
4. **Remove Modifier** addresses a single GUID. **Remove Modifiers For Owner** respects Remove With Owner. **Clear Modifiers** selects persistent (default), transient only or all. Removal changes the live registry. Capture and write again to persist a demolition. An older save can still restore it.

The example Foundation, Clearing and DirtRoad definitions persist. RiverChannel is transient by default so future hydrology can regenerate it. Duplicate its definition under another stable key and enable Persistent for player-dug channels.

The snapshot stores a sorted list of sampled requests with owner and edit GUIDs, definition revisions and resolved foundation heights in cm. It omits generated meshes, foliage, masks and actor references. Loading reuses saved placement decisions and foundation planes, resolves the current assets and rebuilds the index. It does not rerun site selection, slope or earthwork previews. Previously approved saved pairs may still overlap unless now blocked.

Increment **Revision** when changing the meaning of a definition or its curves. Increment the library's **World Revision** for incompatible world generation or interaction changes. PWG checks seed and revisions, without hashing assets or identifying the game map. Unknown schemas, mismatched revisions, invalid IDs, malformed geometry or missing definitions and required surfaces reject the entire restore. Migrate incompatible saves in the game before retrying.

### Debug visualization in Play

Open the gameplay console in a non-Shipping build. The modifier view runs independently of the chunk overlay. No terrain edit is registered by a preview.

| Command | Result |
| --- | --- |
| `pwg.Debug.Modifiers 1` | Show loaded portions of registered modifiers and the legend. An empty registry has no outlines. |
| `pwg.Debug.ModifierPreview DirtRoad 2000 0` | Preview a 20 m straight path centred on the terrain under the screen centre, pointing along world +X. |
| `pwg.Debug.ModifierPreview RiverChannel 3000 180` | Preview a 30 m channel in the reverse direction. Use the authored direction for downhill checks. |
| `pwg.Debug.ModifierPreview Foundation 800 30` | Test a rotated rectangle using the definition width. |
| `pwg.Debug.ModifierFilter DirtRoad` | Restrict registered edits by definition. Omit the key to reset the filter. |
| `pwg.Debug.ModifierPreview off` | Clear the proposal and keep the registered view. |
| `pwg.Debug.Modifiers 0` | Hide the modifier view and discard the proposal. |

**ModifierPreview** takes a library key, optional length in cm and optional yaw in degrees. The centre uses the camera's terrain collision hit, falling back to pawn XY when there is no hit on that manager. Its sample stays where it was created. Run again after moving. Sample paths use the two loaded endpoint elevations. Polygon examples use a rectangle. Boxes and circles use their preset dimensions. A missing terrain sample cancels the console example.

For actual shapes, use **Get Terrain Debug Component → Show Modifier Preview** with the sampled **Request** from Prepare Spline Modifier. Set **Update** and pass the current modifier GUID to test a replacement. Inspect the returned decision. The overlay marks Allow, Review or Reject and lists site issues, overlaps and available measurements. Red path segments indicate failed fall or slope tests. Arrows show point order, independent of water flow. Resubmit when the proposed geometry or definition changes. Registry edits trigger another decision on the next refresh. Call **Clear Modifier Preview** when placement ends.

Under **Terrain Debug Component → Debug Settings → Modifiers** choose definition or owner filters, layer visibility, colours, legend position, stroke width, vertical lift, contour spacing and work limits. Blueprint can also read and set Debug Settings. The view uses the component refresh interval, screen text scale and draw distance. White marks registered cores by default. Amber marks height blending, green foliage clearance, pink paint and snow or rock mask limits, and blue wetness. Coincident contours share one stroke. Hide the higher layer to see the next. Outlines approximate distance limits, not material opacity or water levels.

The overlay projects sampled contours on loaded terrain. It does not force chunk loads. A limited view may simplify or omit geometry. Reduce draw distance, filter the registered set or increase the work budget to inspect dense regions. Long paths, tiny shapes and narrow features may need finer sampling.

### Streaming and performance checks

See [TM 12 measurements and reproduction](Documentation/Verification/TM_12.md) for the adjustable PIE route, live edits, collision accuracy and GPU captures. Use Show Modifier Preview during placement and commit once accepted. Full-resolution collision protects channel accuracy but can cause long game-thread stalls when edited chunks publish together. Wait for the affected chunks to finish refreshing before relying on physical traces.

## Biome atlas

Select the terrain manager and open **Window → PWG Biome Atlas**. The map starts at 12 km across, centered on the manager, with world +Y up. Zoom to inspect smaller transitions or larger patterns. Hover for coordinates in metres, elevation relative to water, the top two biome weights and climate values. The weights of all eligible biomes sum to one. The two displayed values may sum to less.

Under **Biomes → Climate**, adjust **Region Size** (default 2,000 m) and **Transition Width** (200 m), then click **Refresh** in the atlas. These settings control noise wavelength and relative blending softness. Actual widths vary with local climate gradients. **Noise** is the default. **Latitude With Noise** cools the climate away from the equator along world Y. The temperature and precipitation offsets, altitude cooling and climate seed offset do not change terrain heights.

Use the built-in eight rules or create a **PWG Biome Palette** Data Asset and assign it to **Biome Palette**. Each rule has a stable ID, debug color, preferred temperature and moisture, tolerances, minimum altitude in metres above water, and selection weight. The first enabled rule with each ID wins duplicates. An empty palette uses the defaults. Magenta means all rules were excluded by altitude.

Climate maps are sampled on a worker using a snapshot of the terrain settings. The atlas covers unloaded regions without spawning chunks. Precipitation is regional rainfall. Moisture currently accounts for heat and can later receive local water influence. The atlas does not modify terrain materials, foliage or hydrology.

## Surface definitions and libraries

The development map uses a surface library for both Blueprint lookups and ground rendering.

1. In plugin content, duplicate `Surfaces/DA_PWG_Stylized` and the definitions you want to customize. A library copy shares its original definitions until you replace their references.
2. In a **PWG Surface Definition**, set **Primary** base colour and optionally a matching tangent-space normal and linear packed map (red AO, green roughness, blue height). **Secondary** is optional. Configure tile and patch sizes in metres, rotation and rock thresholds in degrees, tint, normal strength, blending and environmental responses.
3. In a **PWG Surface Library**, map each surface name to a definition. Several keys can share a definition. Set an optional fallback for missing entries. Keys are stable names and map order has no meaning.
4. Assign **Surface Library** on the terrain manager under **Biomes**. By default lookup uses the biome ID. Set **Surface Id** on a palette rule to share an existing key or override the default. Keep keys consistent between visual styles.
5. In Blueprint, call **Resolve Biome Surface** on the manager for an active biome ID. Check validity before reading the result. Unset libraries, unknown biomes or unresolved keys without a fallback return null. The library's **Resolve Surface** accepts a surface key directly. Use these lookups on the game thread during setup, outside per-vertex loops.

The starter library uses existing plugin textures as placeholders. Source textures are soft references. Use **Validate Assets** on the definitions and library to catch missing assignments and invalid slope ranges.

### Build the texture arrays

1. Open a saved **PWG Surface Library** such as `Surfaces/DA_PWG_Stylized`. Under **Texture Arrays**, choose a square power-of-two resolution from 64 to 4096. The default is 1024.
2. Click **ValidateTextureArrays** and check **Array Build Report** or the Output Log. This reads the sources and checks the output paths without replacing the last build. Fix the reported problem and repeat. Use a single 2D image per input. Colour requires sRGB, normals require linear Normalmap compression, and packed AO/roughness/height requires linear non-normal data.
3. Click **BuildTextureArrays**. Save the library and all three generated assets together. They live in the adjacent `Generated` folder. Rebuild after changing source textures, layer assignments, keys, fallback, resolution or the roughness used for a missing packed map. The editor does not watch for changes.

The builder resamples the imported top mip into square 8-bit channels without modifying source files. Non-square sources stretch to fit. Normals are renormalized. Missing normals become flat, and missing packed maps use full AO, the definition's roughness and mid-height. The builder limits staged output pixels to 512 MiB and 256 slices. Actual peak editor memory also includes source images and texture compilation.

**Built Slices** maps sorted surface names to aligned primary and secondary indices for **Base Color Array**, **Normal Array** and **Packed ARH Array**. A missing secondary reuses the primary. Identical source combinations share a slice. **Built Fallback** stores the fallback indices, or -1 when absent. Never persist slice numbers across library changes.

### Surface indices and blend weights

On the manager, **Biomes → Surface Blend** controls the visual chunk grid. **Cells Per Chunk** defaults to 32 (33 × 33 points including borders). Zero disables generation. **Max Contributors** keeps the strongest one to four surface keys after combining biome aliases. Regenerate terrain after changing these settings, the palette or the built library. The grid works independently of Biome Tint Strength.

Call **Sample Surface Blend** on a loaded terrain chunk with world XY in centimetres. The result gives surface names, recipe indices, primary and secondary array slices and normalized weights. An empty result means no data at that point. Missing keys use the built fallback when available. Without one, missing contributions are omitted and the remaining weights are normalized. Different recipes can use the same texture slices. Persist names only.

The worker samples the generated height field independently of visual LOD. It stores four unsigned 16-bit indices, four byte weights and two climate bytes per point. Weights total 255 for a populated point. At the default size the base grid costs 15,246 bytes per chunk plus the recipe table and allocation overhead. Chunk reuse clears the grid. Collision meshes skip it.

For material integration, use UV0 with +Y at the top. Fetch the four surrounding grid points without filtering the indices, multiply each weight by its corner's bilinear coefficient, merge by recipe index, keep the strongest contributors and normalize. The universal shader performs this lookup before applying definition-specific height blending and sharpness.

## Universal terrain material

On **PWG Manager → Biomes**, assign **Surface Material** to `MI_PWG_Universal` or another instance of `M_PWG_Universal`, select a built **Surface Library**, then use **Generate Terrain Chunks**. The development level has both assigned. Clear Surface Material to return to the original terrain material. Missing arrays or a disabled grid also select the original path.

- **Edit a definition and regenerate** to change tile size, rotation, normal strength, tint, brightness, saturation, contrast, patch size, variation strength, blend sharpness and height influence. Low Patch Tint and High Patch Tint multiply opposite regions of the noise field. White preserves the source colours.
- **Rebuild the library arrays and regenerate** after texture, key or layer changes, or after editing fallback roughness. Packed maps supply occlusion, roughness and height. Height influences transitions when the packed blue channel varies.
- **Edit the material instance** for global MacroStrength, SecondaryScale, PatchRange (red and green thresholds), UnmappedGround and the PWGVariation noise texture. UnmappedGround also appears in the standalone material preview. Inspect the generated level to see the actual library.
- **PWG bindings** are assigned by the chunk. The lookup texture has one FP32 lane per contributor, storing index × 256 + byte weight. Four temperature/rainfall pairs fit in each subsequent RGBA texel, followed by seven RGBA texels per surface. The chunk caches the texture across mesh LODs and releases its reference on reassignment.

The universal master uses shared environmental layers and retains the shore and lakebed blends. The legacy desert and tundra graph controls below apply only to the original material. Surface definitions now drive those ground colours in the development map.

### Editing the eight built-in biomes

Open `Biomes/DA_PWG_BiomePalette` and expand **Biomes**. Each sample rule has an explicit **Surface Id** matching a key in `Surfaces/DA_PWG_Stylized`. Keep **Id** stable for climate queries, travel and foliage. To reuse an existing ground, change only **Surface Id** and regenerate chunks. Clearing the field uses **Id**. A misspelled key can silently select the library fallback, so check the name with **Sample Surface Blend**.

For unique ground, duplicate a `DA_Surface_*` definition and add it under a new library key. Build and save the library and arrays, assign that key to the rule and regenerate. Editing a shared definition affects every rule using it. The eight sample recipes use 16 dedicated layers. Low and high patch colours, scale, rotation and environmental response are independent per definition.

### Stylized source artwork

Each biome folder under `Surfaces/Stylized` contains two 1024 × 1024 texture sets. BC uses sRGB, N uses linear Normalmap compression and ARH uses linear Masks compression. Each source contains a single tile. Edit or replace these through the definitions as usual. The generator is optional and has no runtime dependencies.

To reproduce the PNGs from the project root, run `python Plugins/ProceduralWorldGeneration/Tools/SurfaceArt/generate.py Saved/PWGSurfaceArt` with NumPy and Pillow installed (tested with 2.5.5 and 13.0.0). Append a biome folder name to restrict generation. In `Tools/SurfaceArt/layers.json`, each pair lists the primary then secondary layer. Each row gives the asset stem, mark type, dark and light sRGB hex values, mark count, radius in pixels and roughness. The stem also seeds the pattern. Preserve stems for reimport. Regeneration overwrites the corresponding local PNGs. Reimport the changed maps, verify compression and sRGB, build and save arrays and library, then regenerate chunks.

Universal foliage blends the biome responses and Ground Tint using climate weights. Changing the surface can affect snow retention while the foliage profile stays keyed to the biome. The three legacy switches only control the old masks and legacy foliage behaviour.

## Independent environmental layers

Open `Surfaces/DA_PWG_Environment` or assign another **PWG Environment Layers** asset on the manager. Regenerate terrain after editing the asset or a surface response. These changes do not require a texture array rebuild. An empty environment slot uses the class defaults.

- **Rock** uses the geometric slope and the surface's **Rock Start Degrees** and **Rock Full Degrees**. **Rock Strength** controls the global contribution.
- **Snow** starts at **Snowline Metres** above the water datum. **Snow Fade Metres** controls the climb to full potential. Snow fades as normalized temperature approaches **Melt Temperature** over **Melt Range**. **Snow Retention** comes from each surface. **Slide Start Degrees**, **Slide End Degrees** and **Drift Strength** control fine coverage on slopes. Biome-aware foliage uses regional snow potential before visual slope and drift detail.
- **Wetness** takes the strongest of regional precipitation scaled by **Rain Amount**, a vertical band above the water datum and a local water mask. The band's height and strength are configurable. **Wetness Response** and global **Wetness Strength** scale the result. Wet ground darkens and approaches **Wet Roughness**. Snow shields the surface below it.

Set the corresponding global strength or snow amount to zero to disable a layer. The universal material does not require the legacy Snow Surface flag or Biome Tint Strength to render snow.

### Local water input

On the manager, **Set Wetness Field** accepts a linear non-virtual 2D texture or linear 2D render target, world origin XY and full size XY in centimetres. The red channel is normalized wetness. UV (0,0) is the supplied origin, U follows +X and V follows +Y. The field contributes zero outside its rectangle. Use a dry margin for a soft boundary. Pass a null texture to clear it. Invalid non-null inputs return false and leave the last field in place. The call updates current chunks and subsequent streamed chunks. For authored maps set **Wetness Mask**, **Wetness Origin** and **Wetness Extent** and regenerate.

This input affects shading only. It does not alter climate queries, river geometry, terrain heights, water levels or gameplay. The global shoreline band is a height approximation. A future hydrology system can supply its own local bank influence through the field.

## Legacy biome ground blending

Select the terrain manager and set **Biomes → Biome Tint Strength** (default 0.75). Set it to zero to restore the original material and skip tint generation. Use **Generate Terrain Chunks** after changing the strength, climate or palette. Refreshing the atlas alone only updates its preview.

Each palette rule has a **Ground Tint** independent of **Debug Color**. Use linear RGB multipliers from 0 to 2. White preserves the base color. PWG blends all eligible rules by weight, then interpolates from white using the manager strength. Areas without an eligible rule keep their original surface.

The terrain mesh worker samples world XY and elevation relative to water at each visual vertex. The master material multiplies GrassColor by `2 * VertexColor.rgb - VertexColor.a` before the grass surface function. White vertices decode to a neutral multiplier. Custom materials can use the same expression. Existing slope, rock, shore, lakebed and texture detail controls still apply. Collision meshes skip this pass.

## Travel to a biome in Play In Editor

Start **Play** with the camera pawn and a single PWG terrain manager. Open **Window → PWG Biome Atlas**, select **Biome blend** or **Dominant**, and click a coloured biome name. **Back** swaps between your last two positions. If the viewport captures the mouse, use **Shift+F1** to release it.

The in-game console also accepts `pwg.Biome.Go Desert`, `pwg.Biome.Go` to list active palette IDs, and `pwg.Biome.Back`. This editor tool moves the possessed pawn and keeps its height above the ground with a minimum clearance of 1 m. It is intended for a free camera. It does not check walkability or obstacles.

For a stronger visual sample, tick **70%+ only** before clicking a name, or run `pwg.Biome.Core Desert`. This requires at least 70% biome weight and 3 m above water. Clear the checkbox to include transition zones again.

Search starts at the pawn and samples outward on a worker thread up to 20 km, refining the first above-water match. It finds an approximate nearest dominant biome. Thin patches can fall between samples. If the pawn is already in that biome on land it stays there. The readout shows the biome weight, distance and world XY. Allow nearby meshes and foliage to stream in after a jump. The saved level is unchanged.

## Environmental queries

Drag from a PWG Terrain Manager reference in Blueprint and choose **Try Get Environment Data**. Supply world XY in centimetres, branch on success and break the result. Check **Has Biome** before reading **Dominant Biome Id**. **Biome Weights** gives the full blend across transitions.

The default **Prefer Loaded** samples procedurally outside loaded terrain without spawning chunks. See the [API reference](Documentation/ProceduralWorldGeneration_API.md#environmental-queries) for source selection and units.

### Desert surface (legacy material)

The built-in Desert rule enables **Desert Surface**. Enable it on a custom palette rule to share this treatment. Regenerate chunks after changing the palette. The visual mesh stores sand coverage in UV1.x. Coverage rises smoothly with the total weight of desert rules and their strength relative to the dominant biome. This makes sand visible in mixed regions without changing the environment query or atlas weights. As with other ground shading, setting **Biome Tint Strength** to zero disables the terrain mask.

The terrain master blends a world-space sand pattern and layered sandstone into the existing land surface before lakebed and shore shading. Adjust **DesertSand**, **DesertSandstone** and **DesertGrain** on the terrain material instance. The pattern does not displace terrain or affect collision. The grass layer uses the same coverage curve to favour the dry biome profile. The sample Desert profile keeps 3.5% of eligible tufts at 61% scale and excludes both flower species at full coverage. Mixed edges can still have neighbouring vegetation.

### Alpine snow

The built-in Alpine rule enables **Snow Surface** and starts 40 m above water. For a custom biome palette, enable **Snow Surface** on the desired rules, adjust their minimum elevation and regenerate the chunks. UV1.y carries regional snow coverage independently of the desert mask in UV1.x. Setting **Biome Tint Strength** to zero disables the terrain mask.

The terrain master uses slope and world-space noise to expose steep rock and break up the snowline. Adjust **AlpineSnow**, **AlpineShade** and **AlpineDrift** in the terrain material instance. Biome-aware foliage fades with regional coverage before the material adds fine detail. Snow has no effect on collision, elevation or climate queries.

Use `pwg.Biome.Core Alpine` in Play in Editor to inspect a mountain and `pwg.Biome.Back` to return.

### Tundra heath (legacy material)

The built-in Tundra rule enables **Tundra Surface**. Enable it on custom palette rules and regenerate chunks to use the same treatment. UV2.x carries the combined coverage. The terrain master blends **TundraLichen**, **TundraHeath** and **TundraFrost** below Alpine snow, using the same noise texture as the snow layer. Steep slopes retain exposed rock.

**TundraGround** and **TundraNormal** default to the grassland texture pair. The custom node uses the ground texture's brightness and its matching normal map for close detail. It fades both at distance, leaving broad, irregular patches of heath and frost. Use a colour texture and a matching tangent-space normal map when overriding these parameters.

Biome-aware foliage increasingly favours the marked rules as coverage rises. The default Tundra profile keeps short grass, occasional Starblooms and no Sunpoppies at full coverage. Frost is visual and does not change the terrain height or climate. Use `pwg.Biome.Core Tundra` in Play in Editor to inspect it.

## Meadow layers

Select the terrain manager and expand **Chunk Generation Parameters** in mesh mode. Keep **Grass Definition** for the base meadow. Add foliage definition assets to **Additional Grass Definitions** for wildflowers or other ground cover. Either field can be empty. Click **Generate Terrain Chunks** after changing assignments.

The optional samples in `Grass/Wildflowers` are `DA_PWG_Starblooms` (blue and ivory) and `DA_PWG_Sunpoppies` (coral and gold). Duplicate a definition to customize its mesh, spacing, patch size, density or surface limits. Use the mesh's material for color and wind. Layers are cosmetic and do not provide collision or navigation.

### Biome-driven foliage

Open a foliage definition and expand **Biomes → Biome Responses**. Use the exact IDs from the manager's biome palette as keys. Regenerate terrain after editing. Each eligible clump samples the climate at its world position and projected mesh elevation relative to water. Shore clearance, height, slope, density, patch and distance limits still apply.

- **Coverage** retains a fraction of eligible clumps from 0 to 1. **Scale** multiplies the random size by 0.1 to 2. Both blend across all contributing biomes. A 75% meadow and 25% desert blend with coverage values of 1 and 0 retains about 75% of candidates. A separate seeded draw keeps surviving clumps at their original coordinates.
- Unlisted IDs use coverage and scale of 1. A layer with explicit responses skips points with no eligible biome. Leave the map empty and **Ground Tint Influence** at 0 to bypass biome sampling entirely.
- **Ground Tint Influence** controls how much of the manager's ground tint reaches the foliage. The grass material multiplies base color by one plus per-instance RGB values in custom data slots 0–2. These slots are only populated when tinting is enabled. Leave influence at zero for unrelated custom data or fixed petal colors.

The sample grass stays dense in temperate meadows and thins in dry or cold regions. Starblooms favour woodland and meadows. Sunpoppies favour open grasslands. The sample definitions retain the existing maximum height of 3,800 cm, so high-altitude rules only contribute where the surface limits allow them.

### Foliage streaming budgets

During gameplay the manager schedules placement only after the requested visual LOD is available. Up to four layer builds can be outstanding, including completed builds awaiting upload. Worker threads project clumps and evaluate biome responses from snapshots. A mesh replacement, range exit or chunk recycle drops the old job. Editor previews and direct component builds remain synchronous.

Under **Terrain → Generation → Submission**, **Max Grass Instances Per Frame** limits new instances across all chunks (default 4,096). **Grass Submission Budget Ms** gives this work a separate soft time limit (default 1.5 ms). Zero removes the time limit. A single section snapshot or upload can run past it. Smaller budgets spread the work across more frames. Terrain readiness does not wait for decorative foliage.

Unreal Insights scopes `PWG_GrassStreaming`, `PWG_GrassPlacement` and `PWG_GrassSubmission` cover manager scheduling, worker placement and game-thread instance uploads respectively.

For custom meshes, enable **Used with Instanced Static Meshes** on the parent material and save it before generating terrain. The sample wind material expects UV0 V to run from 1 at the roots to 0 at the tips.

Empty entries and repeated references are ignored. Each extra layer uses its asset path, seed offset and world seed, so reordering the list leaves placement intact. Moving or renaming an extra definition changes its pattern. The base layer keeps its original seed. Each active layer adds a placement pass and up to three instance batches per chunk. Use shorter generation and cull distances for small details.

## Documentation

- [Gameplay API reference](Documentation/ProceduralWorldGeneration_API.md)
- [Debug functions, console commands, and PWG Monitor](Documentation/ProceduralWorldGeneration_Debug_and_Monitor.md)

## License

[MIT License](LICENSE)
