# Ryes Fork Microgeometry WARP tests

Use Windows with Visual Studio 2022 C++ tools, the Windows SDK, Python 3.9+ and NumPy.
From an x64 Native Tools Command Prompt at the repository root, point the test at the
unmodified Vyrthland 2K AIO mod folder containing `Textures/PBR`.

```bat
python -B tools\ryes-fork-warp\run.py "C:\path\to\Vyrthland - Landscapes - AIO - PBR"
```

Each run compiles a temporary D3D11 renderer under `build/RyesForkChecks/Warp/`,
stages the current `features/Microgeometry` shaders, and binds the isolated 48-byte
settings block using the native defaults and HLSL layout. Textures are read in place.
Results print to the console. A failed check or shader warning exits with an error.

The suite checks 111 material classifications, layer blending, field stability,
distance fades and runtime controls. It does not run Skyrim or validate the full
game constant buffer. No renderer, texture or test file needs to be deployed.
