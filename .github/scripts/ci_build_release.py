"""CI build, standalone verification, and release packaging for HarranPlus.

GitHub Actions runners do not host proprietary Steam game files, so this script:
1. Compiles HarranPlus.asi (+ debug symbols) using the exact pinned Zig 0.15.2 flags
   from tools/dawnshift_config.py.
2. Extracts and SHA-256-verifies winmm.dll from third_party/ultimate-asi-loader-9.7.0.
3. Builds Data3.pak deterministically from src/resources/ (byte-for-byte identical to
   tools/build_resources.py).
4. Runs every standalone offline test in dawnshift_config.command_plan (C++ unit/native
   tests, real Ultimate ASI Loader scenarios, stack artifact audit, and release gates).
5. Validates PE exports/headers and writes the flat 3-file HarranPlus-<VERSION>.zip
   using tools/package_dawnshift.py's exact archive format and license notice.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import build_dawnshift as builder
import dawnshift_config as config
import package_dawnshift as publisher


def build_data3_pak(destination: Path) -> Path:
    resources_root = ROOT / "src/resources"
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as pak:
        for member in config.PAK_MEMBERS:
            src_path = resources_root / member
            if not src_path.is_file():
                raise FileNotFoundError(f"Missing reference resource: {member}")
            info = zipfile.ZipInfo(member, date_time=(2026, 11, 27, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            pak.writestr(info, src_path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    pak_bytes = buf.getvalue()
    with zipfile.ZipFile(io.BytesIO(pak_bytes)) as pak:
        if pak.testzip() is not None:
            raise ValueError("Data3.pak CRC verification failed")
        if pak.namelist() != list(config.PAK_MEMBERS):
            raise ValueError("Data3.pak member list mismatch")
    pak_path = destination / "Data3.pak"
    pak_path.write_bytes(pak_bytes)
    return pak_path


def run_job(job: dict, env: dict, timeout: int = 300) -> tuple[str, int, str]:
    flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
    res = subprocess.run(
        job["command"],
        cwd=job["cwd"],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=timeout,
        creationflags=flags,
    )
    output = res.stdout.decode("utf-8", "replace")
    return job["name"], res.returncode, output


def run_wave(jobs: list[dict], base_env: dict, destination: Path, workers: int) -> None:
    if not jobs:
        return
    if workers <= 1 or len(jobs) == 1:
        for job in jobs:
            name, rc, output = run_job(job, base_env, timeout=600)
            if rc != 0:
                print(f"FAIL {name} (rc={rc}):\n{output}", flush=True)
                raise RuntimeError(f"CI job failed: {name}")
            print(f"PASS {name}", flush=True)
        return

    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = {}
        for idx, job in enumerate(jobs):
            env = dict(base_env)
            env["ZIG_LOCAL_CACHE_DIR"] = str(destination / "zig-local-cache" / f"job-{idx}")
            futures[pool.submit(run_job, job, env, 600)] = job
        for fut in as_completed(futures):
            name, rc, output = fut.result()
            if rc != 0:
                print(f"FAIL {name} (rc={rc}):\n{output}", flush=True)
                raise RuntimeError(f"CI job failed: {name}")
            print(f"PASS {name}", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/ci-release")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "dist/ci")
    parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 2))
    parser.add_argument("--skip-tests", action="store_true", help="Compile & package only (skip standalone test runs)")
    args = parser.parse_args()

    destination = args.build_dir.resolve()
    out_dir = args.out_dir.resolve()
    if destination.exists():
        shutil.rmtree(destination)
    destination.mkdir(parents=True, exist_ok=True)
    out_dir.mkdir(parents=True, exist_ok=True)

    zig_path = ROOT / config.ZIG
    if not zig_path.is_file():
        raise FileNotFoundError(f"Pinned Zig compiler not found at {zig_path}")

    # 1. Extract and verify pinned Ultimate ASI Loader -> winmm.dll
    loader_zip = ROOT / config.LOADER_DIRECTORY / "Ultimate-ASI-Loader_x64.zip"
    with zipfile.ZipFile(loader_zip) as archive:
        loader_bytes = archive.read("dinput8.dll")
    if hashlib.sha256(loader_bytes).hexdigest() != config.LOADER_SHA:
        raise ValueError("Ultimate ASI Loader SHA-256 differs from pinned config.LOADER_SHA")
    (destination / "winmm.dll").write_bytes(loader_bytes)
    print(f"Verified winmm.dll ({len(loader_bytes)} bytes)", flush=True)

    # 2. Build Data3.pak from src/resources/
    pak_path = build_data3_pak(destination)
    print(f"Built Data3.pak ({pak_path.stat().st_size} bytes, sha256={config.digest(pak_path)})", flush=True)

    # 3. Partition dawnshift_config.command_plan into standalone jobs (no local game files)
    sentinel_game = ROOT / "__CI_NO_GAME_FILES__"
    plan = config.command_plan(ROOT, destination, sentinel_game, str(Path(sys.executable).resolve()))
    standalone = [
        job for job in plan
        if not any(str(sentinel_game) in str(item) for item in job["command"] + job["inputs"])
    ]

    # Identify core object compiles, ASI/symbol links, remaining compiles, and executable tests
    obj_compiles = [j for j in standalone if j["kind"] == "compile" and all(o.endswith(".o") for o in j["outputs"])]
    asi_links = [
        j for j in standalone
        if j["kind"] == "compile" and any(Path(o).name in {"HarranPlus.asi", "HarranPlus.symbols.asi"} for o in j["outputs"])
    ]
    other_compiles = [
        j for j in standalone
        if j["kind"] == "compile" and j not in obj_compiles and j not in asi_links
    ]
    run_jobs = [j for j in standalone if j["kind"] in {"run", "scenario", "python-test"}]

    base_env = dict(os.environ)
    base_env.update(
        ZIG_GLOBAL_CACHE_DIR=str(destination / "zig-global-cache"),
        ZIG_LOCAL_CACHE_DIR=str(destination / "zig-local-cache" / "main"),
        PYTHONDONTWRITEBYTECODE="1",
    )

    # Warm Zig global cache sequentially with first C and first C++ object + ASI link,
    # then fan out remaining compiles safely in parallel.
    warm_jobs = []
    remaining_objs = []
    warmed_c = False
    warmed_cpp = False
    for job in obj_compiles:
        if not warmed_c and job["command"][1] == "cc":
            warm_jobs.append(job)
            warmed_c = True
        elif not warmed_cpp and job["command"][1] == "c++":
            warm_jobs.append(job)
            warmed_cpp = True
        else:
            remaining_objs.append(job)

    print(f"=== Phase 1: Compiling {len(obj_compiles)} core objects + ASI ===", flush=True)
    run_wave(warm_jobs, base_env, destination, workers=1)
    run_wave(remaining_objs, base_env, destination, workers=args.jobs)
    run_wave(asi_links, base_env, destination, workers=1)

    if not args.skip_tests:
        print(f"=== Phase 2: Compiling {len(other_compiles)} standalone test targets ===", flush=True)
        # Warm C++ exe link once before parallelizing
        run_wave(other_compiles[:1], base_env, destination, workers=1)
        run_wave(other_compiles[1:], base_env, destination, workers=args.jobs)

        print(f"=== Phase 3: Running {len(run_jobs)} standalone tests & real UAL scenarios ===", flush=True)
        for job in run_jobs:
            if job["kind"] == "scenario":
                builder.prepare_scenario(destination, job["name"])
            name, rc, output = run_job(job, base_env, timeout=300)
            if rc != 0:
                print(f"FAIL {name} (rc={rc}):\n{output}", flush=True)
                raise RuntimeError(f"CI test failed: {name}")
            if job["kind"] == "scenario":
                dawn, peer, _ = config.SCENARIOS[name]
                marker = (
                    f"PASS: real UAL loaded HarranPlus={int(dawn)} peer={int(peer)}; "
                    "WINMM forwarding; no game process or original game calls."
                )
                if marker not in output:
                    raise RuntimeError(f"Scenario {name} missing expected marker:\n{output}")
                if name == "duplicate-asi" and "PASS: SecondCopy.asi loaded separately; both copies inert and stopped." not in output:
                    raise RuntimeError(f"Scenario {name} missing duplicate-asi marker:\n{output}")
            print(f"PASS {name}", flush=True)

    # 4. Validate payloads and write HarranPlus-<VERSION>.zip
    payloads = {
        name: (destination / source).read_bytes()
        for name, source in config.PAYLOADS.items()
    }
    publisher.inspect_pe(payloads["winmm.dll"], "winmm.dll")
    publisher.inspect_pe(payloads["HarranPlus.asi"], "HarranPlus.asi", config.ASI_EXPORTS)

    publisher._archive_notice = publisher.archive_notice(ROOT)
    zip_path = out_dir / f"{config.NAME}.zip"
    if zip_path.exists():
        zip_path.unlink()
    publisher.write_archive(zip_path, payloads)

    with zipfile.ZipFile(zip_path) as archive:
        if archive.testzip() is not None:
            raise ValueError("Release ZIP integrity check failed")
        if {e.filename: archive.read(e) for e in archive.infolist()} != payloads:
            raise ValueError("Release ZIP members/bytes differ from verified payloads")
        if archive.comment != publisher._archive_notice:
            raise ValueError("Release ZIP license notice differs")

    zip_sha = config.digest(zip_path)
    payload_meta = {
        k: {"bytes": len(v), "sha256": hashlib.sha256(v).hexdigest()}
        for k, v in sorted(payloads.items())
    }
    summary = {
        "version": config.VERSION,
        "name": config.NAME,
        "archive": str(zip_path),
        "archive_bytes": zip_path.stat().st_size,
        "archive_sha256": zip_sha,
        "payloads": payload_meta,
        "standalone_jobs_passed": len(standalone) if not args.skip_tests else len(obj_compiles) + len(asi_links),
    }
    (out_dir / "release-meta.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    notes = "\n".join([
        f"## {config.NAME}",
        "",
        "For **Steam Dying Light 1.55 x64** · Single-player only.",
        "Nexus Mods: [HarranPlus - Auto-Loot and Night Mode Buffs](https://www.nexusmods.com/dyinglight/mods/1844?tab=description)",
        "",
        "### Package Contents",
        f"- `HarranPlus.asi` ({payload_meta['HarranPlus.asi']['bytes']} bytes, SHA-256: `{payload_meta['HarranPlus.asi']['sha256']}`)",
        f"- `winmm.dll` ({payload_meta['winmm.dll']['bytes']} bytes, SHA-256: `{payload_meta['winmm.dll']['sha256']}`)",
        f"- `Data3.pak` ({payload_meta['Data3.pak']['bytes']} bytes, SHA-256: `{payload_meta['Data3.pak']['sha256']}`)",
        "",
        f"**Archive SHA-256 (`{config.NAME}.zip`):** `{zip_sha}`",
        "",
        "### Installation",
        f"1. Download and extract `{config.NAME}.zip`.",
        "2. Copy **`HarranPlus.asi`** and **`winmm.dll`** into your game directory (the same folder as **`DyingLightGame.exe`**).",
        "3. Open the **`DW\\`** folder (**`Steam\\steamapps\\common\\Dying Light\\DW\\`**) and back up your existing **`Data3.pak`** (rename to **`Data3.pak.bak`** or move it).",
        "4. Copy **`Data3.pak`** into **`DW\\`**.",
        "5. Run the game! You should see *\"You are playing a modified version\"* on the main menu.",
        "",
    ])
    (out_dir / "release-notes.md").write_text(notes, encoding="utf-8")
    print(json.dumps(summary, indent=2), flush=True)


if __name__ == "__main__":
    main()
