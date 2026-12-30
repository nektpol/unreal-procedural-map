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

The worker samples the original height field independently of visual LOD. It stores four unsigned 16-bit indices, four byte weights and two climate bytes per point. Weights total 255 for a populated point. At the default size this costs 15,246 bytes per chunk plus the recipe table and allocation overhead. Chunk reuse clears the grid. Collision meshes skip it.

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
