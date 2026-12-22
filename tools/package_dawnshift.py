"""Validate complete offline evidence, then atomically publish a new release bundle."""
import argparse
from datetime import datetime
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import sys
import tempfile
import zipfile

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import dawnshift_config as config
from dawnshift_config import ROOT, VERSION, NAME, PAYLOADS
import pe_inspect


def sha(data):
    return hashlib.sha256(data).hexdigest()


def metadata(data):
    return {"bytes": len(data), "sha256": sha(data)}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def strict_equal(left, right):
    # JSON/Python equality alone treats false == 0 and true == 1.
    return json.dumps(left, sort_keys=True) == json.dumps(right, sort_keys=True)


def unique_json(raw):
    def pairs(items):
        result = {}
        for key, value in items:
            require(key not in result, "Duplicate JSON key: " + key)
            result[key] = value
        return result
    return json.loads(raw, object_pairs_hook=pairs)


def member_path(base, relative):
    require(isinstance(relative, str) and relative and "\\" not in relative and ":" not in relative,
            "Unsafe evidence path")
    path = PurePosixPath(relative)
    require(not path.is_absolute() and path.as_posix() == relative and all(p not in {".", ".."} for p in path.parts),
            "Unsafe evidence path")
    target = Path(base) / relative
    require(target.resolve().is_relative_to(Path(base).resolve()) and not target.is_symlink(), "Evidence path escapes build")
    return target


def timestamp(value):
    require(isinstance(value, str), "Missing evidence timestamp")
    result = datetime.fromisoformat(value)
    require(result.tzinfo is not None, "Evidence timestamp needs timezone")
    return result


def inspect_pe(data, name, exports=None, dll=True):
    try:
        pe = pe_inspect.PEImage(data)
        require(pe.machine == pe_inspect.IMAGE_FILE_MACHINE_AMD64 and pe.magic == pe_inspect.IMAGE_NT_OPTIONAL_HDR64_MAGIC,
                name + " must be PE32+ x64")
        require(bool(pe.characteristics & pe_inspect.IMAGE_FILE_DLL) is dll, name + " has wrong PE image type")
        symbols = pe.exports()
        names = [symbol.name.decode("ascii") for symbol in symbols if symbol.name]
        if exports is not None:
            require(sorted(names) == sorted(exports) and len(symbols) == len(exports), name + " exports differ")
            for symbol in symbols:
                require(not symbol.forwarder and symbol.address > 0, name + " has forwarded/null exports")
                section = pe.section_by_rva(symbol.address)
                require(section is not None and bool(section.characteristics & pe_inspect.IMAGE_SCN_MEM_EXECUTE),
                        name + " export is not executable code")
        imports = [dll_name.decode("ascii").lower() for dll_name in pe.imports()]
        require("dyinglight_customgameplay.dll" not in imports, name + " imports the old gameplay DLL")
        return {"machine": "x64", "exports": sorted(names), "imports": sorted(imports)}
    except (pe_inspect.PEFormatError, UnicodeError, AttributeError) as error:
        raise ValueError(name + " is not a valid PE image") from error


def validate_payloads(build, proof, root):
    files = {}
    require(set(proof["payloads"]) == set(PAYLOADS.values()), "Payload metadata set differs")
    for target, source in PAYLOADS.items():
        data = member_path(build, source).read_bytes()
        require(strict_equal(metadata(data), proof["payloads"][source]), "Tested payload changed: " + source)
        files[target] = data
    require(sha(files["winmm.dll"]) == config.LOADER_SHA, "Loader differs from pinned official release")
    inspect_pe(files["winmm.dll"], "winmm.dll")
    inspect_pe(files["HarranPlus.asi"], "HarranPlus.asi", config.ASI_EXPORTS)
    resources_root = root / "src/resources"
    has_reference_resources = resources_root.is_dir()
    try:
        with zipfile.ZipFile(io.BytesIO(files["Data3.pak"])) as pak:
            require(pak.namelist() == list(config.PAK_MEMBERS), "PAK member names/order/duplicates differ")
            for entry in pak.infolist():
                require(not entry.is_dir() and (entry.external_attr >> 16) & 0o170000 == 0o100000,
                        "PAK member must be a regular file")
                member_bytes = pak.read(entry)
                require(entry.file_size == len(member_bytes) and entry.file_size > 0,
                        "PAK member size differs: " + entry.filename)
                if has_reference_resources:
                    original = member_path(resources_root, entry.filename).read_bytes()
                    require(entry.file_size == len(original), "PAK member size differs: " + entry.filename)
                    require(member_bytes == original, "PAK member bytes differ: " + entry.filename)
            require(pak.testzip() is None, "PAK CRC failed")
    except zipfile.BadZipFile as error:
        raise ValueError("Data3.pak is not a valid ZIP") from error
    return files


def validate_records(proof, build, root):
    from build_dawnshift import snapshot_digest
    require(re.fullmatch(r"[0-9a-f]{32}", proof.get("run_id", "")) is not None, "Invalid build run ID")
    require(proof.get("source_id") == snapshot_digest(proof["sources_before"]), "Source ID differs")
    require(proof.get("build_directory") == str(build), "Evidence belongs to another build directory")
    game = Path(proof["game_directory"])
    python = Path(proof["python"])
    require(game.is_absolute() and python.is_absolute(), "Game/interpreter paths must be absolute")
    require(set(proof["game_inputs"]) == set(config.GAME_INPUTS), "Missing original input evidence")
    for name, expected in config.GAME_INPUTS.items():
        item = proof["game_inputs"][name]
        require(item.get("sha256") == expected and type(item.get("bytes")) is int and item["bytes"] > 0,
                "Original input baseline differs: " + name)
    plan = config.command_plan(root, build, game, str(python))
    records = proof.get("commands")
    require(isinstance(records, list) and [row.get("name") for row in records] == [job["name"] for job in plan],
            "Missing, duplicate, reordered or unexpected required commands")
    begin, end = timestamp(proof["started_utc"]), timestamp(proof["finished_utc"])
    require(begin <= end, "Invalid build time interval")
    previous = begin
    produced = {}
    cached = {}
    evidence = {}

    def file_metadata(path):
        path = Path(path)
        key = str(path)
        if key not in cached:
            cached[key] = config.metadata(path)
        return cached[key]

    def bound_inputs(paths):
        result = {}
        for name in paths:
            path = Path(name)
            if path.is_relative_to(game):
                relative = path.relative_to(game).as_posix()
                require(relative in proof["game_inputs"], "Unpinned game input")
                result[name] = proof["game_inputs"][relative]
            else:
                require(path.resolve().is_relative_to(build) and not path.is_symlink(), "Command evidence escapes build")
                result[name] = file_metadata(path)
                if name in produced:
                    require(strict_equal(result[name], produced[name]), "Compiled artifact changed before use")

        return result

    for job, row in zip(plan, records):
        name = job["name"]
        require(row.get("status") == "passed" and type(row.get("exit_code")) is int and row["exit_code"] == 0,
                "Required command failed: " + name)
        for key in ("name", "kind", "command", "cwd"):
            require(strict_equal(row.get(key), job[key]), "Command contract differs: " + name + "/" + key)
        require(row.get("run_id") == proof["run_id"] and row.get("source_id") == proof["source_id"], "Stale command evidence: " + name)
        started, finished = timestamp(row["started_utc"]), timestamp(row["finished_utc"])
        require(previous <= started <= finished <= end, "Command timestamp is stale or out of order: " + name)
        previous = finished
        executable = Path(job["command"][0]).resolve()
        require(strict_equal(row.get("executable"), {"path": str(executable), **file_metadata(executable)}), "Executable hash differs: " + name)
        if job["kind"] == "run":
            require(str(executable) in produced and strict_equal(file_metadata(executable), produced[str(executable)]),
                    "Run has no matching compile output: " + name)
        require(strict_equal(row.get("inputs"), bound_inputs(job["inputs"])), "Command input hashes differ: " + name)
        outputs = bound_inputs(job["outputs"])
        require(strict_equal(row.get("outputs"), outputs), "Compile/output hashes differ: " + name)
        produced.update(outputs)
        require(row.get("log") == "logs/" + name + ".log", "Unexpected command log path")
        log = member_path(build, row["log"]).read_bytes()
        require(strict_equal(metadata(log), {"bytes": row.get("log_bytes"), "sha256": row.get("log_sha256")}), "Log hash/size differs: " + name)
        lines = log.splitlines()
        require(len(lines) >= 2 and lines[0].startswith(b"DAWNSHIFT_BEGIN ") and lines[-1].startswith(b"DAWNSHIFT_END "), "Missing command log envelope: " + name)
        header = {"run_id": proof["run_id"], "source_id": proof["source_id"], "name": name, "command": job["command"]}
        footer = {"run_id": proof["run_id"], "name": name, "status": "passed", "exit_code": 0}
        require(strict_equal(unique_json(lines[0][len(b"DAWNSHIFT_BEGIN "):]), header) and
                strict_equal(unique_json(lines[-1][len(b"DAWNSHIFT_END "):]), footer), "Log belongs to another command/run")
        body = b"\n".join(lines[1:-1])
        if job["kind"] in {"run", "scenario", "python-test", "resource"}:
            require(bool(body.strip()), "Empty test output: " + name)
        if job["kind"] == "python-test":
            require(re.search(rb"Ran [1-9][0-9]* tests?", body) is not None and re.search(rb"(?m)^OK\s*$", body) is not None,
                    "Python tests did not run fully (failure or skip): " + name)
        if job["kind"] == "scenario":
            dawn, peer, subfolder = config.SCENARIOS[name]
            marker = f"PASS: real UAL loaded HarranPlus={int(dawn)} peer={int(peer)}; WINMM forwarding; no game process or original game calls."
            require(marker.encode() in body, "Actual-loader result missing or wrong")
            folder = Path(job["cwd"])
            host = "duplicate_loader_host.exe" if name == "duplicate-asi" else "loader_host.exe"
            expected = {"loader_host.exe": file_metadata(build / host), "winmm.dll": proof["payloads"]["winmm.dll"]}
            if dawn:
                expected[(PurePosixPath(subfolder) / "HarranPlus.asi").as_posix()] = proof["payloads"]["HarranPlus.asi"]
            if peer:
                expected["scripts/PeerProbe.asi"] = file_metadata(build / "PeerProbe.asi")
            if name == "duplicate-asi":
                require(b"PASS: SecondCopy.asi loaded separately; both copies inert and stopped." in body, "Duplicate ASI result missing")
                expected["scripts/SecondCopy.asi"] = proof["payloads"]["HarranPlus.asi"]
            actual = {path.relative_to(folder).as_posix(): file_metadata(path) for path in folder.rglob("*") if path.is_file()}
            require(strict_equal(actual, expected), "Loader fixture bytes/members differ")
        evidence["evidence/" + row["log"]] = log
    expected_scenarios = [{"name": name, "record": name, "actual_loader_used": True, "dawnshift_loaded": dawn,
                           "peer_loaded_once": peer, "game_calls": 0} for name, (dawn, peer, _) in config.SCENARIOS.items()]
    require(strict_equal(proof.get("scenarios"), expected_scenarios), "Actual-loader scenario results differ")
    resource_report = unique_json((build / "resource-report/change_manifest.json").read_bytes())
    require(resource_report.get("original_archive_sha256") == config.BASE_SHA and
            resource_report.get("pak_sha256") == proof["payloads"]["Data3.pak"]["sha256"] and
            resource_report.get("pak_entries") == len(config.PAK_MEMBERS), "Resource report differs")
    return evidence


def validate_build(build, root=ROOT):
    root, build = Path(root).resolve(), Path(build).resolve()
    validation_bytes = (build / "validation.json").read_bytes()
    proof = unique_json(validation_bytes)
    require(proof.get("schema_version") == config.SCHEMA_VERSION and proof.get("version") == VERSION and
            proof.get("status") == "passed" and type(proof.get("exit_code")) is int and proof["exit_code"] == 0,
            "Passing current-schema/current-version build required")
    for key in ("game_started", "installation_performed", "gameplay_verified", "third_party_gameplay_coexistence_verified"):
        require(proof.get(key) is False, "Unsupported verification claim: " + key)
    require(strict_equal(proof.get("resolution"), config.RESOLUTION), "Resolution/exclusion scope differs")
    require(proof.get("runtime_logging") == config.RUNTIME_LOGGING and proof.get("test_scope") == "offline-private-host-and-inert-mappings", "Wrong validation scope")
    snapshot = config.source_snapshot(root)
    require(snapshot and strict_equal(snapshot, proof.get("sources_before")) and strict_equal(snapshot, proof.get("sources_after")), "Source/test/config evidence is stale")
    dependency = root / config.LOADER_DIRECTORY
    loader = {"name": "Ultimate ASI Loader", "version": config.LOADER_VERSION, "architecture": "x64", "sha256": config.LOADER_SHA,
              "upstream_commit": config.LOADER_COMMIT, "archive_sha256": config.digest(dependency / "Ultimate-ASI-Loader_x64.zip"),
              "license_sha256": config.digest(dependency / "LICENSE.txt"), "url": config.LOADER_URL}
    require(strict_equal(proof.get("loader"), loader), "Loader provenance differs")
    evidence = validate_records(proof, build, root)
    files = validate_payloads(build, proof, root)
    files.update(evidence)
    files["validation.json"] = validation_bytes
    return proof, files


_archive_notice = b""


def archive_notice(root):
    return (b"Third-party notices (retained in ZIP comment; payload file count stays three).\n\n" +
            (Path(root) / config.LOADER_DIRECTORY / "LICENSE.txt").read_bytes() + b"\n\n" +
            (Path(root) / "third_party/minhook-1.3.4/LICENSE.txt").read_bytes())


def write_archive(path, files):
    require(set(files) == {"Data3.pak", "winmm.dll", "HarranPlus.asi"}, "ZIP must contain exactly three payload files")
    with zipfile.ZipFile(path, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        require(0 < len(_archive_notice) <= 65535, "ZIP license notice missing or too long")
        archive.comment = _archive_notice
        for relative, data in sorted(files.items()):
            entry = zipfile.ZipInfo(relative, (2026, 12, 4, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)


def verify_stage(folder, archive_path, files):
    actual = {path.relative_to(folder).as_posix(): path.read_bytes() for path in folder.rglob("*") if path.is_file()}
    require(actual == files, "Staged folder differs")
    with zipfile.ZipFile(archive_path) as archive:
        require(archive.testzip() is None and len(archive.infolist()) == len(files), "ZIP integrity failed")
        require({entry.filename: archive.read(entry) for entry in archive.infolist()} ==
                files, "ZIP members/bytes differ")
        require(archive.comment == _archive_notice, "ZIP license notice differs")


def publish(build, root=ROOT, dist=None, *, by_build=False):
    global _archive_notice
    root, build = Path(root).resolve(), Path(build).resolve()
    dist = Path(dist).resolve() if dist else root / "dist"
    if by_build:
        dist = dist / config.digest(build / "validation.json")[:16]
    # One directory rename commits folder, archive and review together. Putting
    # sibling folder/ZIP paths in dist cannot be a single atomic transaction.
    final = dist / NAME
    legacy_zip = dist / (NAME + ".zip")
    if final.exists() or legacy_zip.exists():
        raise FileExistsError("Release already exists; refusing to overwrite")
    proof, verified_files = validate_build(build, root)
    if by_build:
        require(dist.name == sha(verified_files["validation.json"])[:16], "Build evidence changed before staging")
    # Raw compiler/test logs are development evidence retained under --build.
    # The three-file install ZIP omits receipts; retain them beside it in support/.
    files = {name: data for name, data in verified_files.items() if not name.startswith("evidence/")}
    files["LICENSE-ULTIMATE-ASI-LOADER.txt"] = (root / config.LOADER_DIRECTORY / "LICENSE.txt").read_bytes()
    files["LICENSE-MINHOOK.txt"] = (root / "third_party/minhook-1.3.4/LICENSE.txt").read_bytes()
    files["THIRD_PARTY.txt"] = ("HarranPlus includes Ultimate ASI Loader by ThirteenAG, MIT licensed.\n"
                               f"Version: {config.LOADER_VERSION} x64; original dinput8.dll shipped as winmm.dll without byte changes.\n"
                               f"{config.LOADER_URL}\nHarranPlus uses MinHook 1.3.4 with a local disable-thread-IP fix; see included licenses.\n"
                               "The local MinHook fix selects ACTION_DISABLE when disabling an individual hook, so suspended trampoline/relay instruction pointers return to original code before removal.\n").encode()
    manifest = {"schema_version": config.SCHEMA_VERSION, "name": "HarranPlus", "display_name": "哈兰增强", "version": VERSION,
                "release_scope": ("Night Mode widened to game clock 20:00-07:00 (raw phases 0 and 2..7 plus raw phase 1 between 06:00-07:00 or >=20:00). "
                                  "Night ordinary forward/backward/strafe/sprint movement 1.5x, full-health lock, melee zero-stamina, weapon zero-durability loss, unlimited grapple, 3x UV duration/recharge and 1.25x UV suppression, and zero-consumption for verified ammo, throwables and ItemType_Injector boosters. "
                                  "All-day 10.0 m automatic pickup (loose drops, human/infected corpses, containers, desk spawners, collectables, nine ordinary use-on-pickup foods and single recoverable arrows/bolts) with full-inventory/full-ammo backoff until inventory changes. Grapple range 75 m, three daytime uses and 3x per-use recharge. 1/3 ordinary search/open time, 2.0s non-resetting delay + 20%/s daytime regeneration, normal flashlight 1.5x brightness/range and 1.25x beam, unified 15% per-attacker grab admission with pause-aware 8.0s deny cooldown and 10.0s post-grab grace, 5x kick base damage, 5x ammo cap, 3x backpack, instant craft and relaxed lockpicking."),
                "edition": config.PROFILE, "package_name": config.NAME,
                "runtime_scope_baseline": config.RUNTIME_BASELINE, "release_baseline": config.RELEASE_BASELINE, "game_version": config.GAME_VERSION,
                "installation": "manual-copy", "payloads": {name: metadata(files[name]) for name in PAYLOADS}, "loader": proof["loader"],
                "build_evidence": {"path": str(build / "validation.json"), "sha256": sha(files["validation.json"])},
                "sources": proof["sources_after"], "gameplay_verified": False, "installation_performed": False,
                "actual_universal_loader_tested": True, "multiplayer_verified": False, "runtime_logging": config.RUNTIME_LOGGING,
                "third_party_gameplay_coexistence_verified": False, "resolution": config.RESOLUTION,
                "support_files": {name: metadata(data) for name, data in files.items() if name not in PAYLOADS}}
    files["manifest.json"] = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode()
    support_files = {name: data for name, data in files.items() if name not in PAYLOADS}
    files = {name: data for name, data in files.items() if name in PAYLOADS}
    _archive_notice = archive_notice(root)
    dist.mkdir(parents=True, exist_ok=True)
    lock = dist / ("." + NAME + ".lock")
    with lock.open("x", encoding="utf-8") as stream:
        stream.write(str(os.getpid()))
    try:
        if final.exists() or legacy_zip.exists():
            raise FileExistsError("Release already exists; refusing to overwrite")
        with tempfile.TemporaryDirectory(prefix="." + NAME + ".staging-", dir=dist) as temporary:
            stage = Path(temporary)
            folder = stage / NAME
            folder.mkdir()
            for relative, data in files.items():
                path = member_path(folder, relative)
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open("xb") as stream:
                    stream.write(data)
            support = stage / "support"
            support.mkdir()
            for relative, data in support_files.items():
                (support / relative).write_bytes(data)
            archive_path = stage / (NAME + ".zip")
            write_archive(archive_path, files)
            verify_stage(folder, archive_path, files)
            require({p.relative_to(support).as_posix(): p.read_bytes() for p in support.rglob("*") if p.is_file()} == support_files,
                    "Support files outside ZIP differ")
            # Revalidate raw evidence and sources after writing the ZIP; no final
            # paths exist if copying, compression, validation or this check fails.
            fresh, fresh_files = validate_build(build, root)
            require(strict_equal(fresh, proof) and fresh_files == verified_files, "Build evidence changed while staging")
            require(config.source_snapshot(root) == proof["sources_after"], "Sources changed while staging")
            report = {"status": "passed", "version": VERSION, "archive": str(final / (NAME + ".zip")),
                      "folder": str(final / NAME), "archive_digest": metadata(archive_path.read_bytes()),
                      "member_count": len(files), "payload_count": len(PAYLOADS), "support_files_outside_zip": sorted(support_files), "zip_layout": "flat-three-payloads", "gameplay_verified": False,
                      "installation_performed": False, "packager_sha256": config.digest(root / "tools/package_dawnshift.py")}
            (stage / "package-review.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
            if final.exists() or legacy_zip.exists():
                raise FileExistsError("Release appeared during staging; refusing overwrite")
            # Windows rename is non-replacing. The lock serializes publishers;
            # the new directory is visible only after this same-volume rename.
            stage.rename(final)
        return report
    finally:
        lock.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--by-build", action="store_true", help="Group packages by validation report hash under dist")
    args = parser.parse_args()
    print(json.dumps(publish(args.build, by_build=args.by_build), ensure_ascii=False))


if __name__ == "__main__":
    main()
