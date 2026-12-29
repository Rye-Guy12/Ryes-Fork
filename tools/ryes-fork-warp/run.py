"""Verify Vyrthland Microgeometry against real DDS inputs on D3D11 WARP."""
import argparse
import csv
import re
import shutil
import struct
import subprocess
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "build/RyesForkChecks/Warp"
SOURCE = ROOT / "features/Microgeometry/Shaders/Microgeometry"
CHANNELS = ("stone", "earth", "woodland", "sand")
# Texture stem, UV centre and tile size in game units.
SURFACES = {
    "stone": ("Mountains/mountainslab02", 0.31, 0.41, 330),
    "earth": ("dirtpath01", 0.525, 0.384, 202),
    "woodland": ("pineforest02", 0.25, 0.315, 204),
    "sand": ("coastbeach01", 0.43, 0.53, 195),
    "gravel": ("rocks01", 0.39, 0.715, 217),
    "snow": ("snow01", 0.42, 0.545, 210),
}


def check(ok, message):
    if not ok:
        raise AssertionError(message)
    print("PASS ", message, flush=True)


def prepare(work):
    """Keep the shader struct and native defaults in sync with this checkout."""
    for name in ("Field.hlsli", "Vyrthland.hlsli"):
        shutil.copyfile(SOURCE / name, work / name)
    common = (ROOT / "package/Shaders/Common/SharedData.hlsli").read_text(encoding="utf-8")
    layout = re.search(r"struct MicrogeometrySettings\s*\{.*?\};", common, re.S)
    header = (ROOT / "src/Features/Microgeometry.h").read_text(encoding="utf-8")
    native = re.search(r"struct alignas\(16\) Settings\s*\{(.*?)\};", header, re.S)
    if not layout or not native:
        raise ValueError("Missing Microgeometry settings declaration")
    (work / "Settings.hlsli").write_text(
        "namespace SharedData {\n" + layout[0] +
        "\ncbuffer FeatureData : register(b6) { MicrogeometrySettings microgeometrySettings; };\n}\n",
        encoding="utf-8")
    fields = re.findall(r"\b(uint32_t|float)\s+(\w+)\s*=\s*([\d.]+)f?;", native[1])
    if [t for t, _, _ in fields] != ["uint32_t"] + ["float"] * 7 + ["uint32_t"] * 4:
        raise ValueError("Expected the three-register Microgeometry settings layout")
    subprocess.run(["cl.exe", "/nologo", "/std:c++17", "/EHsc", "/O2", "/MT",
                    HERE / "render.cpp", "/link", "d3d11.lib", "d3dcompiler.lib"], cwd=work, check=True)
    return {key: float(value) if kind == "float" else int(value) for kind, key, value in fields}


class Fixture:
    def __init__(self, work, pack):
        self.work = work
        self.pack = pack
        self.defaults = prepare(work)

    def render(self, test, width, height, textures=(), defines=None, **settings):
        unknown = settings.keys() - self.defaults.keys()
        if unknown:
            raise ValueError(f"Unknown settings {unknown}")
        values = self.defaults | settings
        (self.work / "settings.bin").write_bytes(struct.pack("<I7f4I", *values.values()))
        source = (HERE / f"{test}.hlsl").read_text(encoding="utf-8")
        macros = "".join(f"#define {k} {v}\n" for k, v in (defines or {}).items())
        (self.work / "test.hlsl").write_text(macros + source, encoding="utf-8")
        subprocess.run([self.work / "render.exe", "test.hlsl", "out.bin",
                        str(width), str(height), *textures], cwd=self.work, check=True)
        pixels = np.fromfile(self.work / "out.bin", dtype="<f4").reshape(height, width, 4)
        if not np.isfinite(pixels).all():
            raise AssertionError(f"Non-finite pixels in {test} {defines} {settings}")
        return pixels

    def surface(self, material, baseline=False, mode=1, width=224, height=128,
                distance=0.28, span=0.35, **settings):
        stem, u, v, tile = SURFACES[material]
        textures = [self.pack / "Textures/PBR/landscape" / (stem + suffix + ".dds")
                    for suffix in ("", "_n", "_rmaos", "_p")]
        defines = dict(BASELINE=int(baseline), MODE=mode, WIDTH=width, HEIGHT=height,
                       CENTER=f"float2({u},{v})", TILE=tile, DISTANCE=distance, SPAN=span)
        return self.render("surface", width, height, textures, defines, **settings)


def materials(fixture):
    with (HERE / "materials.csv").open(encoding="utf-8", newline="") as file:
        rows = list(csv.DictReader(file))
    paths = [fixture.pack / row["Path"] for row in rows]
    installed = set((fixture.pack / "Textures/PBR").rglob("*_rmaos.dds"))
    if len(paths) != 111 or len(installed) != 111 or set(paths) != installed:
        raise ValueError(f"Expected the 111 RMAOS maps in materials.csv, found {len(installed)} in {fixture.pack}")
    examples, counts = {}, Counter()
    for i in range(0, len(paths), 4):
        batch = paths[i:i + 4]
        pixels = fixture.render("classify", len(batch), 1, batch, {"BLEND": 0})[0]
        for j, pixel in enumerate(pixels, i):
            name = rows[j]["Response"]
            expected = [name == channel for channel in CHANNELS]
            if name not in (*CHANNELS, "off") or not np.array_equal(pixel, expected):
                raise AssertionError(f"{paths[j]} expected {name}, received {pixel}")
            counts[name] += 1
            examples.setdefault(name, paths[j])
    check(sum(counts.values()) == 111, "111 Vyrthland maps matched " + str(dict(counts)))
    layers = [examples[c] for c in CHANNELS]
    mixed = fixture.render("classify", 3, 1, layers, {"BLEND": 1})[0]
    for label, pixel in zip(("weighted blend", "non-PBR exclusion", "zero-weight exclusion"), mixed):
        check(np.array_equal(pixel, [0.125, 0.25, 0.5, 0.125]), label)


def field(fixture):
    a = fixture.render("contract", 1024, 6)
    check(np.isfinite(a).all(), "finite visibility and positioning values")
    for v, title in zip(a[:2, :, :2], ("distance", "pixel footprint")):
        check((v[0] == 1).all() and (v[-1] == 0).all() and (np.diff(v, axis=0) <= 1e-6).all(),
              title + " fade decreases from one to zero over 1024 samples")
    check((a[2, :, :3] == 0).all() and np.allclose(a[3, :, :3], [1, -2, 0]),
          "valid UV offset and zero-area fallback")
    delta = np.abs(a[4] - a[5]).max()
    check(delta < 0.005, f"world rebasing maximum difference {delta:.6f}")
    near = dict(width=576, height=324, distance=0.33, span=1)
    for name in SURFACES:
        base = fixture.surface(name, baseline=True, **near)
        active = fixture.surface(name, **near)
        colour = fixture.surface(name, mode=2, **near)
        n = active[:, :, :3]
        rms = np.sqrt(np.mean((base[:, :, :3] - n) ** 2))
        check(np.max(np.abs(np.linalg.norm(n, axis=2) - 1)) < 1e-5
              and (active[:, :, 3] >= 0).all() and (active[:, :, 3] <= 1).all()
              and (colour >= 0).all() and (colour[:, :, 3] <= 1.001).all()
              and (0.001 < rms < 0.22 if name != "snow" else np.array_equal(base, active)),
              f"{name} normals, roughness and AO. Near normal RMS delta {rms:.5f}")
    far = dict(width=320, height=192, distance=3.5, span=1)
    check(np.array_equal(fixture.surface("stone", baseline=True, **far), fixture.surface("stone", **far)),
          "distant normals and roughness exactly unchanged")
    active = fixture.surface("stone", **near)
    for feature in ("Parallax", "FineGrain"):
        reduced = fixture.surface("stone", **near, **{feature: 0})
        check(np.std(active - reduced) > 0.0001, feature + " independently changes relief")


def controls(surface):
    labels = [(0.08, 0.55, 0.95), (0.95, 0.27, 0.05), (0.11, 0.8, 0.21), (0.93, 0.76, 0.12)]
    for name, colour in zip(CHANNELS, labels):
        base = surface(name, baseline=True)
        zero = surface(name, **{name.title(): 0})
        check(np.array_equal(zero, base) and not np.array_equal(surface(name), base),
              name + " gain zero restores baseline normals and roughness")
        debug = surface(name, mode=2, ShowMaterials=1)
        check(np.allclose(debug[:, :, :3], colour, atol=1e-6, rtol=0)
              and np.array_equal(debug[:, :, 3], surface(name, baseline=True, mode=2)[:, :, 3]),
              name + " debug colour and unchanged AO")
    base = surface("stone", baseline=True)
    for overrides in (dict(Enabled=0), dict(Strength=0), dict(ShowMaterials=1),
                      dict(FullMetres=0.05, EndMetres=0.10)):
        check(np.array_equal(surface("stone", **overrides), base),
              f"{overrides} restores baseline normals and roughness")
    check(np.array_equal(surface("stone", Sand=0), surface("stone")), "sand gain independent of stone")
    check(np.array_equal(surface("snow", mode=2, ShowMaterials=1), surface("snow", baseline=True, mode=2)),
          "debug tint excluded from snow")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack", type=Path, help="Vyrthland 2K AIO mod root containing Textures/PBR")
    args = parser.parse_args()
    if not (args.pack / "Textures/PBR").is_dir():
        parser.error("Pass the Vyrthland mod folder containing Textures/PBR")
    if not shutil.which("cl.exe"):
        parser.error("Run from an x64 Native Tools Command Prompt for Visual Studio")
    OUT.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=OUT) as work:
        fixture = Fixture(Path(work), args.pack.resolve())
        materials(fixture)
        field(fixture)
        controls(fixture.surface)


if __name__ == "__main__":
    main()
