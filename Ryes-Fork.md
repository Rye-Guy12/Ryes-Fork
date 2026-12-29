# Ryes Fork with Vyrthland Microgeometry

Built on [Bottled Shaders 2.2.0](https://github.com/InTheBottle/Bottled-Shaders/commit/37f048c6eefcde6b4c6db3d42a421ac72dc4a49d) and Community Shaders. The dev branch includes the December 29, 2026 Bottle-Compendium revision. [The packaged guide](package/Ryes-Fork.txt) describes profile switching, default settings and rollback.

## What changed

- The Ryes Fork Workbench, artwork and theme sit on the updated editor. Weather Director keeps Skyrim weather selection opt-in.
- Microgeometry 0.1.0 is a native feature in World under Materials. Its three registers are appended to the shared feature buffer. Persistent controls are serialized through the main settings system. Debug colors only last for the session.
- The deferred True PBR lighting shader checks the existing Vyrthland 2K packed maps. Two fixed mip-6 samples identify the supported material class. Replacement or resized textures may no longer match. No additional landscape assets are distributed.
- Six terrain layers and two neighboring layers contribute according to their current blend weights. The direct path uses height-blended weights. Virtual terrain pages store the final blend, so close-range material matching uses the vertex weights and can differ at a mixed edge. Missing pages stay neutral. The bake pass and vertex shaders exclude the effect.
- This is close-range shading and micro parallax. It leaves mesh shape, collision and the distance silhouette unchanged.

## Build and checks

Use the upstream [build instructions](README.md) with the pinned submodules and the ALL preset. The Release target is CommunityShaders. Use a fresh staging folder with CMake install to collect the plugin, runtime libraries, features and licenses. Keep the DLL and shaders from the same build together. The SKSE plugin and feature settings paths are shared with Bottled Shaders.

- Run `python -B tools/extract-i18n.py --check` to check the English strings.
- Run `python -B package/RyesFork-Checks/Test_Weather_Model.py` on source or the corresponding installed file. The C++ regression is `tests/test_weather_front_model.cpp`.
- Run `python -B tools/verify-ryes-fork-shaders.py` with the Windows SDK, Git and the pinned base commit available. The matrix compares the upstream build, Ryes Fork with the define omitted and Ryes Fork with the define enabled.
- Follow [the D3D11 WARP instructions](tools/ryes-fork-warp/README.md) to test the material table, blend weights, field and live controls against local Vyrthland maps. These tests exercise the isolated pixel code. A Skyrim run is needed to check the final rendering and frame time.
