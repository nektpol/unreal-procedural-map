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

## Biome atlas

Select the terrain manager and open **Window → PWG Biome Atlas**. The map starts at 12 km across, centered on the manager, with world +Y up. Zoom to inspect smaller transitions or larger patterns. Hover for coordinates in metres, elevation relative to water, the top two biome weights and climate values. The weights of all eligible biomes sum to one. The two displayed values may sum to less.

Under **Biomes → Climate**, adjust **Region Size** (default 2,000 m) and **Transition Width** (200 m), then click **Refresh** in the atlas. These settings control noise wavelength and relative blending softness. Actual widths vary with local climate gradients. **Noise** is the default. **Latitude With Noise** cools the climate away from the equator along world Y. The temperature and precipitation offsets, altitude cooling and climate seed offset do not change terrain heights.

Use the built-in eight rules or create a **PWG Biome Palette** Data Asset and assign it to **Biome Palette**. Each rule has a stable ID, debug color, preferred temperature and moisture, tolerances, minimum altitude in metres above water, and selection weight. The first enabled rule with each ID wins duplicates. An empty palette uses the defaults. Magenta means all rules were excluded by altitude.

Climate maps are sampled on a worker using a snapshot of the terrain settings. The atlas covers unloaded regions without spawning chunks. Precipitation is regional rainfall. Moisture currently accounts for heat and can later receive local water influence. The atlas does not modify terrain materials, foliage or hydrology.

## Biome ground blending

Select the terrain manager and set **Biomes → Biome Tint Strength** (default 0.75). Set it to zero to restore the original material and skip tint generation. Use **Generate Terrain Chunks** after changing the strength, climate or palette. Refreshing the atlas alone only updates its preview.

Each palette rule has a **Ground Tint** independent of **Debug Color**. Use linear RGB multipliers from 0 to 2. White preserves the base color. PWG blends all eligible rules by weight, then interpolates from white using the manager strength. Areas without an eligible rule keep their original surface.

The terrain mesh worker samples world XY and elevation relative to water at each visual vertex. The master material multiplies GrassColor by `2 * VertexColor.rgb - VertexColor.a` before the grass surface function. White vertices decode to a neutral multiplier. Custom materials can use the same expression. Existing slope, rock, shore, lakebed and texture detail controls still apply. Collision meshes skip this pass.

## Environmental queries

Drag from a PWG Terrain Manager reference in Blueprint and choose **Try Get Environment Data**. Supply world XY in centimetres, branch on success and break the result. Check **Has Biome** before reading **Dominant Biome Id**. **Biome Weights** gives the full blend across transitions.

The default **Prefer Loaded** samples procedurally outside loaded terrain without spawning chunks. See the [API reference](Documentation/ProceduralWorldGeneration_API.md#environmental-queries) for source selection and units.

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
