"""Compare clean upstream shaders with the working tree, with MICROGEOMETRY off and on.

Run python -B tools/verify-ryes-fork-shaders.py [--baseline-only] from this repo.
The native weather define comes from the staged SharedData.hlsli. Nothing is deployed.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import io
import json
from pathlib import Path
import re
import subprocess
import tarfile
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/RyesForkChecks"
CACHE = OUT / "cache"
COMPILER = Path("C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64/fxc.exe")
BASE = "37f048c6eefcde6b4c6db3d42a421ac72dc4a49d"
MAIN = "Lighting.hlsl"
PBR = "PSHADER DEFERRED TRUE_PBR"
MESH = PBR + " VC"
LAND = PBR + " LANDSCAPE"
EM = " EXTENDED_MATERIALS"
VT = EM + " EM_TERRAIN_VT"
BLEND = " TERRAIN_BLENDING"
LINEAR = " ENABLE_LL ENABLE_ACESCG REVERSE_Z"
WET = " WETNESS_EFFECTS WETNESS_RAIN_FLOW SKYLIGHTING SNOW_COVER"
WEATHER = (LINEAR + BLEND + WET + " TERRAIN_VARIATION LIGHT_LIMIT_FIX TERRAIN_HELPER"
           " TERRAIN_SHADOWS DYNAMIC_CUBEMAPS IBL LOD_BLENDING VOLUMETRIC_SHADOWS"
           " SCREEN_SPACE_SHADOWS CLOUD_SHADOWS PHYSICAL_SKY WATER_EFFECTS SSS")
# Six base textures and two runtime seam textures now share a single permutation.
ENABLED = {
    "land-weather": LAND + EM + WEATHER + " LOD_LAND_BLEND",
    "land-vt-weather": LAND + VT + WEATHER + " LOD_LAND_BLEND",
    "mesh-weather": MESH + EM + WEATHER,
    "land": LAND,
    "land-extended": LAND + EM,
    "land-variation": LAND + EM + BLEND + LINEAR + " TERRAIN_VARIATION",
    "land-wet-snow": LAND + EM + BLEND + LINEAR + WET,
    "land-vt": LAND + VT + BLEND,
    "land-vt-variation": LAND + VT + LINEAR + " TERRAIN_VARIATION",
    "mesh": MESH,
    "mesh-extended": PBR + EM,
    "mesh-blending": MESH + EM + BLEND,
    "mesh-projected": MESH + EM + LINEAR + " PROJECTED_UV",
    "mesh-variation": MESH + EM + BLEND + LINEAR + " TERRAIN_VARIATION",
    "mesh-wet-snow": MESH + EM + WET + LINEAR,
    "mesh-vt": MESH + VT + BLEND,
}
EXCLUDED = {
    "alpha": MESH + EM + " DO_ALPHA_TEST",
    "decals": MESH + EM + " DO_ALPHA_TEST DEPTH_WRITE_DECALS",
    "skinned": MESH + EM + " SKINNED",
    "lod-objects": MESH + " LODOBJECTS",
    "lod-objects-hd": MESH + " LODOBJECTSHD",
    "lod-land": "PSHADER DEFERRED LODLANDSCAPE VC" + VT,
    "legacy-land": "PSHADER DEFERRED LANDSCAPE" + EM + BLEND,
    "legacy-mesh": "PSHADER DEFERRED VC" + EM + BLEND,
    "forward": "PSHADER TRUE_PBR VC" + EM + BLEND,
    "vertex-mesh": "VSHADER DEFERRED TRUE_PBR VC" + EM + BLEND,
    "vertex-land": "VSHADER DEFERRED TRUE_PBR LANDSCAPE VC" + EM + BLEND,
    "vt-bake": LAND + VT + BLEND + " EM_VT_BAKE",
    "vt-bake-vs": "VSHADER DEFERRED TRUE_PBR LANDSCAPE VC EM_VT_BAKE" + VT,
}
CASES = {name: (MAIN, flags) for name, flags in {**ENABLED, **EXCLUDED}.items()}
CASES.update({
    "rain": ("Particle.hlsl", "PSHADER ENVCUBE RAIN"),
    "real-rain": ("Particle.hlsl", "PSHADER ENVCUBE RAIN REAL_RAIN PHYSICAL_SKY" + LINEAR),
    "spawn": ("ParticleSim/SpawnCS.hlsl", "CSHADER SKYLIGHTING" + BLEND + LINEAR),
    "fog": ("ExponentialHeightFog/VolumetricFogMaterialCS.hlsl", "CSHADER EXP_HEIGHT_FOG"),
    "reflection-fog": ("ViewAtmosphere/Reflection.cs.hlsl", "CSHADER EXP_HEIGHT_FOG PHYSICAL_SKY" + LINEAR),
    "fog-far": ("ExponentialHeightFog/VolumetricFogMaterialCS.hlsl", "CSHADER EXP_HEIGHT_FOG VOLUMETRIC_FOG_FAR_GRID" + LINEAR),
})


def baseline(rev):
    data = subprocess.check_output(["git", "archive", "--format=tar", rev, "--",
        ":(glob)package/Shaders/**/*.hlsl*", ":(glob)features/*/Shaders/**/*.hlsl*"], cwd=ROOT)
    files = {}
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for member in sorted(archive, key=lambda m: (m.name.startswith("features/"), m.name)):
            if member.isfile() and member.name.endswith((".hlsl", ".hlsli")):
                files[member.name.split("/Shaders/", 1)[1]] = archive.extractfile(member).read()
    return files


def working():
    files = {}
    for root in [ROOT/"package/Shaders", *sorted((ROOT/"features").glob("*/Shaders"))]:
        for path in root.rglob("*.hlsl*"):
            if path.suffix in (".hlsl", ".hlsli") and path.is_file():
                files[path.relative_to(root).as_posix()] = path.read_bytes()
    return files


def digest(data):
    return sha256(data).hexdigest()


def compile_stage(stage, files, args):
    manifest = {k: digest(v) for k, v in files.items()}
    fingerprint = digest(json.dumps([manifest, digest(args.fxc.read_bytes())], sort_keys=True).encode())
    with TemporaryDirectory(dir=OUT) as temp:
        tree = Path(temp)
        for key, data in files.items():
            dest = tree / key
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)

        def build(label):
            shader, flags = CASES[label]
            defines = flags.split()
            if stage == "enabled":
                defines.append("MICROGEOMETRY")
            profile = next(p for key, p in (("VSHADER","vs_5_0"),("PSHADER","ps_5_0"),("CSHADER","cs_5_0")) if key in defines)
            entry = "TerrainVTBakePS" if "EM_VT_BAKE" in defines and "PSHADER" in defines else "main"
            opt = "/Od" if label.endswith("-weather") else "/O3"
            opts = ["/nologo", "/Ges", opt, "/E", entry, "/T", profile] + ["/D"+k+"=1" for k in defines]
            key = digest(json.dumps([fingerprint, shader, opts]).encode())
            cached = CACHE / (key + ".json")
            if not args.rebuild and cached.is_file():
                try:
                    rec = json.loads(cached.read_text(encoding="utf-8"))
                    if rec["opts"] == opts and rec["shader"] == shader and rec.get("hash"):
                        return rec
                except (KeyError, ValueError, OSError):
                    pass
            output = tree / (label + ".dxbc")
            cmd = [args.fxc, *opts, "/I", tree, "/Fo", output, tree / shader]
            run = subprocess.run(cmd, cwd=tree, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            messages = run.stdout.decode("utf-8", "replace").replace(str(tree), "Shaders").strip().replace("\r\n", "\n")
            warnings = [re.sub(r"\(\d+,\d+(?:-\d+)?\):", ":", line)
                        for line in messages.splitlines() if re.search(r"\bwarning\b", line, re.I)]
            binary = output.read_bytes() if output.exists() else b""
            ok = run.returncode == 0 and binary.startswith(b"DXBC")
            rec = dict(opts=opts, shader=shader, size=len(binary), hash=digest(binary) if ok else None,
                       warnings=warnings, diagnostics=messages)
            if ok:
                cached.write_text(json.dumps(rec), encoding="utf-8")
            print(stage, label, len(binary) if ok else messages, flush=True)
            return rec

        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = dict(zip(CASES, pool.map(build, CASES)))
    log = dict(fxc=str(args.fxc), base=args.base, fingerprint=fingerprint, manifest=manifest, cases=results)
    (OUT / f"FXC-{stage}.json").write_text(json.dumps(log, indent=2), encoding="utf-8")
    return log


def compare(upstream, disabled, enabled):
    base, off, on = (stage["cases"] for stage in (upstream, disabled, enabled))
    issues = []
    changed = Counter()
    warning_counts = [sum(len(result["warnings"]) for result in stage.values()) for stage in (base, off, on)]
    new_warnings = failures = 0
    table = ["case\topt\tbaseBytes\toffBytes\tonBytes\tbaseVsOff\toffVsOn\tbaseWarnings\toffWarnings\tonWarnings"]
    for label in CASES:
        a, b, c = base[label], off[label], on[label]
        expected = label in ENABLED
        diff = b["hash"] != c["hash"]
        if not all(row["hash"] for row in (a, b, c)):
            issues.append(label + " failed to compile")
            failures += 1
        elif diff != expected:
            issues.append(label + (" unexpectedly changed" if diff else " did not change"))
        for first, second, pair in ((a, b, "upstream to off"), (b, c, "off to on")):
            new = Counter(second["warnings"]) - Counter(first["warnings"])
            if new:
                new_warnings += sum(new.values())
                issues.append(f"{label} {pair} new warnings {dict(new)}")
        if b["hash"] and c["hash"]:
            changed[diff] += 1
        cols = [label, a["opts"][2], a["size"], b["size"], c["size"],
                a["hash"] != b["hash"], diff, *(len(r["warnings"]) for r in (a,b,c))]
        table.append("\t".join(map(str, cols)))
    (OUT/"FXC-comparison.tsv").write_text("\n".join(table)+"\n", encoding="utf-8")
    lines = [f"{len(CASES)} cases per stage. Upstream, working tree, working tree + MICROGEOMETRY.",
             "Landscape uses 6 base layers and 2 borrowed layers selected at runtime.",
             f"{changed[True]} changed and {changed[False]} identical with MICROGEOMETRY enabled vs omitted.",
             f"{failures} failed cases and {new_warnings} new warnings. Warning counts by stage {warning_counts}.",
             "Full weather uses /Od. Other variants use /O3. DXBC sizes do not measure performance.",
             *issues, "FAIL" if issues else "PASS"]
    (OUT/"FXC-summary.txt").write_text("\n".join(lines)+"\n", encoding="utf-8")
    # A compact build record. The three FXC-<stage>.json files retain raw diagnostics.
    report = {
        "status": lines[-1],
        "summary": lines[:-1],
        "baseRevision": upstream["base"],
        "compiler": enabled["fxc"],
        "compilerAndSourceSha256": enabled["fingerprint"],
        "changedSourceSha256": {file: value for file, value in enabled["manifest"].items()
                                if upstream["manifest"].get(file) != value},
        "counts": {"casesPerStage": len(CASES), "changed": changed[True], "identical": changed[False],
                   "failed": failures, "newWarnings": new_warnings},
        "cases": {
            label: {
                "shader": on[label]["shader"],
                "enabledOptions": " ".join(on[label]["opts"]),
                "differWhenEnabled": label in ENABLED,
                "upstreamSha256": base[label]["hash"],
                "disabledSha256": off[label]["hash"],
                "enabledSha256": on[label]["hash"],
                "warningsByStage": [len(s[label]["warnings"]) for s in (base, off, on)],
            } for label in CASES
        },
    }
    (OUT/"FXC-result.json").write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
    print("\n".join(lines))
    if issues:
        raise SystemExit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-only", action="store_true")
    parser.add_argument("--rebuild", action="store_true")
    parser.add_argument("--jobs", type=int, choices=(1, 2), default=2)
    parser.add_argument("--base", default=BASE)
    parser.add_argument("--fxc", type=Path, default=COMPILER)
    args = parser.parse_args()
    args.fxc = args.fxc.resolve(strict=True)
    CACHE.mkdir(parents=True, exist_ok=True)
    before = compile_stage("upstream", baseline(args.base), args)
    failures = [k for k,v in before["cases"].items() if not v["hash"]]
    if failures:
        raise SystemExit("Upstream failures: " + ", ".join(failures))
    print("Upstream passed", len(before["cases"]), "cases.", flush=True)
    if args.baseline_only:
        return
    tree = working()
    off = compile_stage("disabled", tree, args)
    on = compile_stage("enabled", tree, args)
    if tree != working():
        raise SystemExit("Shader files changed during verification. Run again.")
    compare(before, off, on)


if __name__ == "__main__":
    main()
