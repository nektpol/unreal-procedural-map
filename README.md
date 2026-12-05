# Procedural World Generation

Procedural World Generation (PWG) is an Unreal Engine plugin for generating and streaming chunk-based terrain. It includes a runtime terrain API, an in-world debug overlay, and an editor monitor for profiling generation and streaming.

## Features

- Seeded terrain generation with configurable noise, height curves, and terrain palettes.
- Chunk streaming with visual levels of detail, collision, and gameplay-controlled streaming sources.
- Blueprint and C++ APIs for terrain readiness, height, slope, and surface queries.
- In-world debug tools and PWG Monitor for frame timing, generation requests, memory, and recording exports.

## Getting started

1. Copy the plugin into your project’s `Plugins/ProceduralWorldGeneration/` directory and build the project from source if prompted.
2. Enable **ProceduralWorldGeneration** in **Edit → Plugins** and restart the editor if prompted. The plugin uses Unreal Engine’s **Procedural Mesh Component** plugin.
3. Enable **Show Plugin Content** in the Content Browser. Open the included `DevelopProceduralWorld` example map, or add `BP_TerrainManager` to your own level.
4. Start Play In Editor to see terrain streaming. Open **Window → PWG Monitor** to inspect performance, or run `pwg.Debug 1` in the gameplay console to enable the overlay in a non-Shipping build.

The runtime and editor modules were built with Unreal Engine 5.8. For native integration, add `ProceduralWorldGeneration` to the consuming module’s dependencies.

## Documentation

- [Gameplay API reference](Documentation/ProceduralWorldGeneration_API.md)
- [Debug functions, console commands, and PWG Monitor](Documentation/ProceduralWorldGeneration_Debug_and_Monitor.md)

## License

[MIT License](LICENSE)
