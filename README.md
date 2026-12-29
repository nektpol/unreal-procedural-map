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

## Meadow layers

Select the terrain manager and expand **Chunk Generation Parameters** in mesh mode. Keep **Grass Definition** for the base meadow. Add foliage definition assets to **Additional Grass Definitions** for wildflowers or other ground cover. Either field can be empty. Click **Generate Terrain Chunks** after changing assignments.

The optional samples in `Grass/Wildflowers` are `DA_PWG_Starblooms` (blue and ivory) and `DA_PWG_Sunpoppies` (coral and gold). Duplicate a definition to customize its mesh, spacing, patch size, density or surface limits. Use the mesh's material for color and wind. Layers are cosmetic and do not provide collision or navigation.

For custom meshes, enable **Used with Instanced Static Meshes** on the parent material and save it before generating terrain. The sample wind material expects UV0 V to run from 1 at the roots to 0 at the tips.

Empty entries and repeated references are ignored. Each extra layer uses its asset path, seed offset and world seed, so reordering the list leaves placement intact. Moving or renaming an extra definition changes its pattern. The base layer keeps its original seed. Each active layer adds a placement pass and up to three instance batches per chunk. Use shorter generation and cull distances for small details.

## Documentation

- [Gameplay API reference](Documentation/ProceduralWorldGeneration_API.md)
- [Debug functions, console commands, and PWG Monitor](Documentation/ProceduralWorldGeneration_Debug_and_Monitor.md)

## License

[MIT License](LICENSE)
