"""Build and validate DawnShift offline; original game files are read-only inputs."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid
import zipfile

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import dawnshift_config as config
from dawnshift_config import ROOT, VERSION, LOADER_SHA, LOADER_COMMIT, digest, metadata


def source_snapshot():
    return config.source_snapshot(ROOT)


def snapshot_digest(snapshot):
    return hashlib.sha256(json.dumps(snapshot, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def utc_now():
    return datetime.now(timezone.utc).isoformat()


def check_game_inputs(game):
    result = {}
    for name, expected in config.GAME_INPUTS.items():
        entry = metadata(game / name)
        if entry["sha256"] != expected:
            raise ValueError("Original game input differs from pinned baseline: " + name)
        result[name] = entry
    return result


def prepare_scenario(destination, name):
    dawn, peer, subfolder = config.SCENARIOS[name]
    folder = destination / "fixtures" / (name + " space")
    folder.mkdir(parents=True, exist_ok=False)
    for filename in ("loader_host.exe", "winmm.dll"):
        source = "duplicate_loader_host.exe" if name == "duplicate-asi" and filename == "loader_host.exe" else filename
        shutil.copyfile(destination / source, folder / filename)
    if dawn:
        plugins = folder / subfolder
        plugins.mkdir(exist_ok=True)
        shutil.copyfile(destination / "HarranPlus.asi", plugins / "HarranPlus.asi")
    if peer:
        (folder / "scripts").mkdir()
        shutil.copyfile(destination / "PeerProbe.asi", folder / "scripts/PeerProbe.asi")
    if name == "duplicate-asi":
        (folder / "scripts").mkdir(exist_ok=True)
        shutil.copyfile(destination / "HarranPlus.asi", folder / "scripts/SecondCopy.asi")


def execute(job, destination, environment, run_id, source_id, timeout=300):
    """Always retain a record and log, including spawn errors and timeouts."""
    record = {key: job[key] for key in ("name", "kind", "command", "cwd")}
    record.update(run_id=run_id, source_id=source_id, started_utc=utc_now(), status="running", exit_code=None,
                  log="logs/" + job["name"] + ".log", inputs={}, outputs={})
    log = destination / record["log"]
    log.parent.mkdir(exist_ok=True)
    header = {"run_id": run_id, "source_id": source_id, "name": job["name"], "command": job["command"]}
    with log.open("xb") as stream:
        stream.write(("DAWNSHIFT_BEGIN " + json.dumps(header, sort_keys=True) + "\n").encode())
        stream.flush()
        try:
            executable = Path(job["command"][0]).resolve()
            record["executable"] = {"path": str(executable), **metadata(executable)}
            record["inputs"] = {path: metadata(path) for path in job["inputs"]}
            for output in job["outputs"]:
                if Path(output).exists():
                    raise FileExistsError("Refusing stale command output: " + output)
            flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
            result = subprocess.run(job["command"], cwd=job["cwd"], env=environment, stdout=stream,
                                    stderr=subprocess.STDOUT, timeout=timeout, creationflags=flags)
            record["exit_code"] = result.returncode
            if result.returncode:
                raise RuntimeError("Command returned " + str(result.returncode))
            if metadata(executable) != {key: record["executable"][key] for key in ("bytes", "sha256")}:
                raise ValueError("Executable changed during execution")
            if record["inputs"] != {path: metadata(path) for path in job["inputs"]}:
                raise ValueError("Command inputs changed during execution")
            record["outputs"] = {path: metadata(path) for path in job["outputs"]}
            record["status"] = "passed"
        except Exception as error:
            record.update(status="failed", failure=f"{type(error).__name__}: {error}")
            stream.write(("\nDAWNSHIFT_ERROR " + record["failure"] + "\n").encode())
        finally:
            record["finished_utc"] = utc_now()
            footer = {"name": job["name"], "run_id": run_id, "status": record["status"], "exit_code": record["exit_code"]}
            stream.write(("\nDAWNSHIFT_END " + json.dumps(footer, sort_keys=True) + "\n").encode())
    record["log_sha256"] = digest(log)
    record["log_bytes"] = log.stat().st_size
    return record


def save_report(destination, report):
    temporary = destination / "validation.json.tmp"
    temporary.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for delay in (0.025, 0.05, 0.1, 0.2, 0.4, None):
        try:
            temporary.replace(destination / "validation.json")
            return
        except PermissionError as error:
            if delay is None or getattr(error, "winerror", None) not in (5, 32, 33):
                raise
            time.sleep(delay)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--game-dir", type=Path, required=True, help="Original 1.55 game resources and DLLs; no game process is launched")
    args = parser.parse_args()
    game = args.game_dir.resolve()
    game_inputs = check_game_inputs(game)
    destination = (args.output or ROOT / "build" / (config.NAME.lower() + "-" + uuid.uuid4().hex[:8])).resolve()
    if destination == ROOT or destination.is_relative_to(game):
        raise ValueError("Build output must be a new directory outside the original game")
    destination.mkdir(parents=True, exist_ok=False)
    before = source_snapshot()
    run_id = uuid.uuid4().hex
    report = {"schema_version": config.SCHEMA_VERSION, "version": VERSION, "status": "running", "exit_code": None,
              "run_id": run_id, "source_id": snapshot_digest(before), "started_utc": utc_now(),
              "build_directory": str(destination), "python": str(Path(sys.executable).resolve()), "game_directory": str(game),
              "game_inputs": game_inputs, "sources_before": before, "commands": [], "scenarios": [],
              "game_started": False, "installation_performed": False, "gameplay_verified": False,
              "third_party_gameplay_coexistence_verified": False, "resolution": config.RESOLUTION,
              "runtime_logging": config.RUNTIME_LOGGING, "test_scope": "offline-private-host-and-inert-mappings"}
    environment = dict(os.environ)
    environment.update(ZIG_GLOBAL_CACHE_DIR=str(destination / "zig-global-cache"),
                       ZIG_LOCAL_CACHE_DIR=str(destination / "zig-local-cache"), PYTHONDONTWRITEBYTECODE="1")

    save_report(destination, report)
    try:
        dependency = ROOT / config.LOADER_DIRECTORY
        archive = dependency / "Ultimate-ASI-Loader_x64.zip"
        with zipfile.ZipFile(archive) as package:
            loader = package.read("dinput8.dll")
        if hashlib.sha256(loader).hexdigest() != LOADER_SHA:
            raise ValueError("Official loader differs from pinned reference")
        (destination / "winmm.dll").write_bytes(loader)
        report["loader"] = {"name": "Ultimate ASI Loader", "version": config.LOADER_VERSION, "architecture": "x64",
                            "sha256": LOADER_SHA, "upstream_commit": LOADER_COMMIT, "archive_sha256": digest(archive),
                            "license_sha256": digest(dependency / "LICENSE.txt"), "url": config.LOADER_URL}
        for job in config.command_plan(ROOT, destination, game, report["python"]):
            if job["kind"] == "scenario":
                prepare_scenario(destination, job["name"])
            record = execute(job, destination, environment, run_id, report["source_id"],
                             timeout=600 if job["kind"] in {"compile", "resource", "python-test"} else 60)
            report["commands"].append(record)
            save_report(destination, report)
            if record["status"] != "passed":
                raise RuntimeError(job["name"] + " failed; inspect " + str(destination / record["log"]))
            if job["kind"] == "scenario":
                dawn, peer, _ = config.SCENARIOS[job["name"]]
                report["scenarios"].append({"name": job["name"], "record": job["name"], "actual_loader_used": True,
                                            "dawnshift_loaded": dawn, "peer_loaded_once": peer, "game_calls": 0})
            print("PASS " + job["name"], flush=True)
        after = source_snapshot()
        if after != before or check_game_inputs(game) != game_inputs:
            raise ValueError("Build inputs changed during validation")
        report.update(status="passed", exit_code=0, sources_after=after, finished_utc=utc_now(),
                      payloads={name: metadata(destination / name) for name in config.PAYLOADS.values()})
        save_report(destination, report)
        # Apply the same gate before build success and before publishing.
        import package_dawnshift
        package_dawnshift.validate_build(destination, ROOT)
    except BaseException as error:
        report.update(status="failed", exit_code=1, failure=f"{type(error).__name__}: {error}")
        raise
    finally:
        report["finished_utc"] = utc_now()
        save_report(destination, report)
    print("DAWNSHIFT_BUILD " + str(destination), flush=True)


if __name__ == "__main__":
    main()
