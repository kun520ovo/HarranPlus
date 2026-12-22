"""Independent gate regressions. Synthetic receipts are NEVER gameplay evidence.

All outputs live under TemporaryDirectory. A positive synthetic fixture exercises
the validator's contract; native production compilation belongs to the full build.
"""
import copy
import io
import json
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import time
import unittest
from unittest import mock
import warnings
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import dawnshift_config as config
import build_dawnshift as builder
import package_dawnshift as publisher
import build_resources as resources


def test_pe(exports, machine=0x8664):
    """Small parseable, non-runnable x64 DLL for PE/export gate tests only."""
    data = bytearray(0x1000)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x84, machine, 1, 0, 0, 0, 240, 0x2022)
    opt = 0x98
    struct.pack_into("<H", data, opt, 0x20b)
    struct.pack_into("<Q", data, opt + 24, 0x180000000)
    struct.pack_into("<II", data, opt + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, opt + 56, 0x2000, 0x200)
    struct.pack_into("<I", data, opt + 108, 16)
    struct.pack_into("<II", data, opt + 112, 0x1000, 0x200)
    section = opt + 240
    data[section:section + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", data, section + 8, 0xe00, 0x1000, 0xe00, 0x200)
    struct.pack_into("<I", data, section + 36, 0x60000020)
    n = len(exports)
    struct.pack_into("<IIHHIIIIIII", data, 0x200, 0, 0, 0, 0, 0x1060, 1, n, n, 0x1080, 0x10c0, 0x1100)
    data[0x260:0x269] = b"test.dll\0"
    offset = 0x340
    for index, name in enumerate(exports):
        struct.pack_into("<I", data, 0x280 + 4 * index, 0x1800 + 8 * index)
        struct.pack_into("<I", data, 0x2c0 + 4 * index, offset + 0xe00)
        struct.pack_into("<H", data, 0x300 + 2 * index, index)
        value = name.encode() + b"\0"
        data[offset:offset + len(value)] = value
        offset += len(value)
    return bytes(data)


class FixedVersionTests(unittest.TestCase):
    def test_version_is_pinned_across_release_inputs(self):
        self.assertEqual(config.VERSION, "1.0.0")
        scope = json.loads((ROOT / "src/policy/release_scope.json").read_text(encoding="utf-8"))
        self.assertEqual(scope["version"], config.VERSION)
        self.assertEqual(config.NAME, "HarranPlus-1.0.0")


class ReportTests(unittest.TestCase):
    def test_transient_report_lock_preserves_previous_report(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            builder.save_report(folder, {"status": "running"})
            original = Path.replace
            error = PermissionError("reader holds report")
            error.winerror = 5
            attempts = []

            def replace(source, destination):
                attempts.append(source)
                self.assertEqual(json.loads(destination.read_bytes())["status"], "running")
                if len(attempts) < 3:
                    raise error
                return original(source, destination)

            with mock.patch.object(Path, "replace", replace), mock.patch.object(builder.time, "sleep") as wait:
                builder.save_report(folder, {"status": "passed"})
            self.assertEqual(wait.call_count, 2)
            self.assertEqual(json.loads((folder / "validation.json").read_bytes())["status"], "passed")

    def test_persistent_report_lock_fails_after_bounded_retry(self):
        error = PermissionError("persistent lock")
        error.winerror = 32
        with tempfile.TemporaryDirectory() as directory, mock.patch.object(Path, "replace", side_effect=error), \
                mock.patch.object(builder.time, "sleep") as wait:
            with self.assertRaises(PermissionError):
                builder.save_report(Path(directory), {})
            self.assertEqual(wait.call_count, 5)


class GateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with zipfile.ZipFile(ROOT / config.LOADER_DIRECTORY / "Ultimate-ASI-Loader_x64.zip") as archive:
            cls.loader = archive.read("dinput8.dll")

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="dawnshift-gate-")
        self.addCleanup(self.cleanup_temporary)
        self.root = Path(self.temporary.name).resolve()
        self.build = self.root / "build"
        self.game = self.root / "original-read-only"
        self.build.mkdir()
        for name in (*config.TOOL_SOURCES,
                     "third_party/minhook-1.3.4/LICENSE.txt", config.LOADER_DIRECTORY + "/LICENSE.txt", config.LOADER_DIRECTORY + "/Ultimate-ASI-Loader_x64.zip"):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, path)
        for name in config.PAK_MEMBERS:
            path = self.root / "src/resources" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            source = ROOT / "src/resources" / name
            path.write_bytes(source.read_bytes() if source.is_file() else f"synthetic {name}\n".encode())
        (self.root / "tests").mkdir()
        (self.root / "tests/fixture.cpp").write_text("// synthetic gate fixture\n")
        compiler = self.root / config.ZIG
        compiler.parent.mkdir(parents=True)
        compiler.write_bytes(b"synthetic compiler - never executed")
        (self.build / "HarranPlus.asi").write_bytes(test_pe(config.ASI_EXPORTS))
        (self.build / "winmm.dll").write_bytes(self.loader)
        self.write_pak()
        self.snapshot = config.source_snapshot(self.root)
        self.proof = {
            "schema_version": config.SCHEMA_VERSION, "version": config.VERSION, "status": "passed", "exit_code": 0,
            "run_id": "1" * 32, "source_id": builder.snapshot_digest(self.snapshot),
            "build_directory": str(self.build), "python": str(Path(sys.executable).resolve()), "game_directory": str(self.game),
            "started_utc": "2026-12-03T00:00:00+00:00", "finished_utc": "2026-12-03T01:00:00+00:00",
            "sources_before": self.snapshot, "sources_after": self.snapshot,
            "game_inputs": {name: {"bytes": 100, "sha256": digest} for name, digest in config.GAME_INPUTS.items()},
            "game_started": False, "installation_performed": False, "gameplay_verified": False,
            "third_party_gameplay_coexistence_verified": False, "resolution": config.RESOLUTION,
            "runtime_logging": config.RUNTIME_LOGGING, "test_scope": "offline-private-host-and-inert-mappings",
            "scenarios": [], "commands": [], "payloads": {},
            "loader": {"name": "Ultimate ASI Loader", "version": config.LOADER_VERSION, "architecture": "x64", "sha256": config.LOADER_SHA,
                       "upstream_commit": config.LOADER_COMMIT, "archive_sha256": config.digest(self.root / config.LOADER_DIRECTORY / "Ultimate-ASI-Loader_x64.zip"),
                       "license_sha256": config.digest(self.root / config.LOADER_DIRECTORY / "LICENSE.txt"), "url": config.LOADER_URL},
        }
        self.plan = config.command_plan(self.root, self.build, self.game, self.proof["python"])
        for job in self.plan:
            for name in job["outputs"]:
                path = Path(name)
                path.parent.mkdir(parents=True, exist_ok=True)
                if not path.exists():
                    path.write_bytes(b"synthetic gate-test output, never execute")
            if job["kind"] == "scenario":
                builder.prepare_scenario(self.build, job["name"])
                dawn, peer, _ = config.SCENARIOS[job["name"]]
                self.proof["scenarios"].append({"name": job["name"], "record": job["name"], "actual_loader_used": True,
                                               "dawnshift_loaded": dawn, "peer_loaded_once": peer, "game_calls": 0})
            row = {key: job[key] for key in ("name", "kind", "command", "cwd")}
            row.update(status="passed", exit_code=0, run_id=self.proof["run_id"], source_id=self.proof["source_id"],
                       started_utc="2026-12-03T00:30:00+00:00", finished_utc="2026-12-03T00:30:00+00:00", log="logs/" + job["name"] + ".log")
            self.proof["commands"].append(row)
        self.refresh()

    def cleanup_temporary(self):
        # Windows scanners may briefly hold freshly copied loader DLLs. Retry
        # this known temporary tree, without suppressing persistent failures.
        for attempt in range(20):
            try:
                self.temporary.cleanup()
                return
            except PermissionError:
                if attempt == 19:
                    raise
                time.sleep(0.1)

    def write_pak(self, names=None, altered=None):
        names = list(config.PAK_MEMBERS) if names is None else names
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(self.build / "Data3.pak", "w") as pak:
                for name in names:
                    data = altered if altered is not None else (self.root / "src/resources" / name).read_bytes()
                    info = zipfile.ZipInfo(name)
                    info.external_attr = 0o100644 << 16
                    pak.writestr(info, data)

    def refresh(self):
        """Rebind synthetic evidence to changed bytes to test semantic gates."""
        self.proof["payloads"] = {name: config.metadata(self.build / name) for name in config.PAYLOADS.values()}
        (self.build / "resource-report/change_manifest.json").write_text(json.dumps({
            "original_archive_sha256": config.BASE_SHA, "pak_sha256": config.digest(self.build / "Data3.pak"), "pak_entries": len(config.PAK_MEMBERS)}))
        for job, row in zip(self.plan, self.proof["commands"]):
            exe = Path(job["command"][0]).resolve()
            row["executable"] = {"path": str(exe), **config.metadata(exe)}
            row["inputs"] = {path: self.proof["game_inputs"][Path(path).relative_to(self.game).as_posix()] if Path(path).is_relative_to(self.game)
                             else config.metadata(path) for path in job["inputs"]}
            row["outputs"] = {path: config.metadata(path) for path in job["outputs"]}
            self.log(row, self.body(job))
        self.save()

    def body(self, job):
        if job["kind"] == "scenario":
            dawn, peer, _ = config.SCENARIOS[job["name"]]
            duplicate = "PASS: SecondCopy.asi loaded separately; both copies inert and stopped.\n" if job["name"] == "duplicate-asi" else ""
            return duplicate + f"PASS: real UAL loaded HarranPlus={int(dawn)} peer={int(peer)}; WINMM forwarding; no game process or original game calls.\n"
        if job["kind"] == "python-test":
            return "Ran 20 tests in 0.1s\n\nOK\n"
        return "synthetic gate fixture only\n"

    def log(self, row, body):
        begin = {"run_id": row["run_id"], "source_id": row["source_id"], "name": row["name"], "command": row["command"]}
        end = {"run_id": row["run_id"], "name": row["name"], "status": row["status"], "exit_code": row["exit_code"]}
        log = self.build / row["log"]
        log.parent.mkdir(exist_ok=True)
        log.write_bytes(("DAWNSHIFT_BEGIN " + json.dumps(begin) + "\n" + body + "\nDAWNSHIFT_END " + json.dumps(end) + "\n").encode())
        row.update(log_sha256=config.digest(log), log_bytes=log.stat().st_size)

    def save(self):
        (self.build / "validation.json").write_text(json.dumps(self.proof), encoding="utf-8")

    def row(self, name):
        return next(row for row in self.proof["commands"] if row["name"] == name)

    def reject(self, pattern):
        self.save()
        with self.assertRaisesRegex((ValueError, FileNotFoundError), pattern):
            publisher.validate_build(self.build, self.root)

    def test_complete_synthetic_contract_is_accepted(self):
        proof, files = publisher.validate_build(self.build, self.root)
        self.assertEqual(proof["version"], config.VERSION)
        self.assertIn("evidence/logs/run-transaction_lifecycle_tests.log", files)

    def test_reported_exploit_empty_commands_false_scenarios_text_payloads(self):
        self.proof["commands"] = []
        self.proof["scenarios"][0]["actual_loader_used"] = False
        (self.build / "HarranPlus.asi").write_bytes(b"not an executable")
        (self.build / "Data3.pak").write_bytes(b"not a ZIP")
        self.reject("required commands")

    def test_missing_compile_and_run_are_individually_rejected(self):
        original = copy.deepcopy(self.proof["commands"])
        for name in ("compile-policy", "run-policy", "compile-transaction_lifecycle_tests", "run-transaction_lifecycle_tests", "test-release-gate"):
            with self.subTest(name=name):
                self.proof["commands"] = [row for row in original if row["name"] != name]
                self.reject("required commands")
        self.proof["commands"] = original

    def test_duplicate_or_reordered_commands(self):
        self.proof["commands"][1] = self.proof["commands"][0]
        self.reject("required commands")

    def test_false_or_wrong_type_scenario_flags(self):
        original = copy.deepcopy(self.proof["scenarios"])
        for key, value in (("actual_loader_used", False), ("actual_loader_used", 1), ("dawnshift_loaded", False), ("game_calls", False), ("game_calls", 1)):
            with self.subTest(key=key, value=value):
                self.proof["scenarios"] = copy.deepcopy(original)
                self.proof["scenarios"][0][key] = value
                self.reject("scenario results")

    def test_failure_boolean_exit_and_command_changes(self):
        row = self.row("run-policy")
        for value in (1, False, "0"):
            row["exit_code"] = value
            self.reject("command failed")
        row["exit_code"] = 0
        row["command"] = [str(Path(sys.executable).resolve()), "-c", "pass"]
        self.reject("Command contract")

    def test_missing_and_tampered_logs(self):
        path = self.build / self.row("run-policy")["log"]
        path.write_text("PASS")
        self.reject("Log hash")
        path.unlink()
        self.reject(".*")

    def test_old_run_log_even_when_rehashed(self):
        row = self.row("run-policy")
        row["run_id"] = "2" * 32
        self.log(row, "old PASS")
        row["run_id"] = self.proof["run_id"]
        self.reject("another command/run")

    def test_stale_command_source_and_timestamps(self):
        row = self.row("run-policy")
        row["source_id"] = "0" * 64
        self.reject("Stale command")
        row["source_id"] = self.proof["source_id"]
        row["started_utc"] = "2025-01-01T00:00:00+00:00"
        self.reject("timestamp")

    def test_empty_test_output_and_skipped_python_suite(self):
        row = self.row("run-policy")
        self.log(row, "")
        self.reject("Empty test output")
        self.log(row, "PASS\n")
        self.log(self.row("test-resources"), "Ran 13 tests in 0.1s\nOK (skipped=7)\n")
        self.reject("did not run fully")

    def test_wrong_loader_marker(self):
        self.log(self.row("standalone-asi"), "PASS: real UAL loaded HarranPlus=0 peer=0;\n")
        self.reject("Actual-loader result")

    def test_changed_test_executable(self):
        (self.build / "policy.exe").write_bytes(b"new executable, old records")
        self.reject("output hashes|Executable hash")

    def test_compile_run_hash_disagreement(self):
        self.row("run-policy")["executable"]["sha256"] = "0" * 64
        self.reject("Executable hash")

    def test_stale_config_or_test_source(self):
        (self.root / "tools/dawnshift_config.py").write_text("# changed constant\n")
        self.reject("stale")

    def test_payloads_cannot_be_plain_text_even_when_rebound(self):
        (self.build / "HarranPlus.asi").write_bytes(b"not PE")
        for name, (dawn, _, subfolder) in config.SCENARIOS.items():
            if dawn:
                (self.build / "fixtures" / (name + " space") / subfolder / "HarranPlus.asi").write_bytes(b"not PE")
        (self.build / "fixtures/duplicate-asi space/scripts/SecondCopy.asi").write_bytes(b"not PE")
        self.refresh()
        self.reject("valid PE")

    def test_duplicate_asi_must_have_matching_input_and_presence_result(self):
        row = self.row("duplicate-asi")
        self.log(row, "PASS: real UAL loaded HarranPlus=1 peer=0; WINMM forwarding; no game process or original game calls.\n")
        self.reject("Duplicate ASI result")
        self.log(row, self.body(next(job for job in self.plan if job["name"] == "duplicate-asi")))
        (self.build / "fixtures/duplicate-asi space/scripts/SecondCopy.asi").write_bytes(b"wrong copy")
        self.reject("input hashes")

    def test_x86_and_wrong_exports(self):
        for image, message in ((test_pe(config.ASI_EXPORTS, 0x14c), "x64"), (test_pe(["WrongExport"]), "exports")):
            with self.subTest(message=message):
                with self.assertRaisesRegex(ValueError, message):
                    publisher.inspect_pe(image, "test.asi", config.ASI_EXPORTS)

    def test_nonzip_pak_even_when_rehashed(self):
        (self.build / "Data3.pak").write_bytes(b"not zip")
        self.refresh()
        self.reject("valid ZIP")

    def test_missing_duplicate_or_altered_pak_member(self):
        for names, altered, message in ((config.PAK_MEMBERS[:-1], None, "member"),
                                        (list(config.PAK_MEMBERS) + [config.PAK_MEMBERS[-1]], None, "member"),
                                        (config.PAK_MEMBERS, b"wrong bytes", "member")):
            with self.subTest(message=message, count=len(names)):
                self.write_pak(names, altered)
                self.refresh()
                self.reject(message)

    def test_validate_build_without_reference_resources_dir(self):
        shutil.rmtree(self.root / "src/resources")
        snapshot = config.source_snapshot(self.root)
        self.proof.update(sources_before=snapshot, sources_after=snapshot, source_id=builder.snapshot_digest(snapshot))
        for row in self.proof["commands"]:
            row["source_id"] = self.proof["source_id"]
        self.refresh()
        proof, _ = publisher.validate_build(self.build, self.root)
        self.assertEqual(proof["version"], config.VERSION)
        self.write_pak(altered=b"")
        self.refresh()
        self.reject("member size")

    def test_pak_traversal_and_extra_member(self):
        with zipfile.ZipFile(self.build / "Data3.pak", "a") as pak:
            pak.writestr("../outside.txt", "bad")
        self.refresh()
        self.reject("member")

    def test_wrong_loader_hash(self):
        # Create the corrupt sample in a fresh directory. Truncating a freshly
        # copied real DLL can fail while Windows scanners briefly map the image.
        corrupt = self.root / "wrong-loader-build"
        corrupt.mkdir()
        for name in config.PAYLOADS.values():
            if name == "winmm.dll":
                (corrupt / name).write_bytes(b"not official")
            else:
                shutil.copyfile(self.build / name, corrupt / name)
        self.proof["payloads"]["winmm.dll"] = config.metadata(corrupt / "winmm.dll")
        with self.assertRaisesRegex(ValueError, "Loader differs"):
            publisher.validate_payloads(corrupt, self.proof, self.root)

    def test_log_path_escape(self):
        self.row("run-policy")["log"] = "../outside.log"
        self.reject("log path")

    def test_failed_stage_never_creates_release_or_overwrites_history(self):
        dist = self.root / "dist"
        old = dist / "DawnShift-0.2.2.zip"
        dist.mkdir()
        old.write_bytes(b"preserve old release")
        with mock.patch.object(publisher, "write_archive", side_effect=OSError("injected disk failure")):
            with self.assertRaisesRegex(OSError, "injected"):
                publisher.publish(self.build, self.root)
        self.assertEqual([p.name for p in dist.iterdir()], [old.name])
        self.assertEqual(old.read_bytes(), b"preserve old release")

    def test_stale_evidence_during_staging_never_commits(self):
        original = publisher.write_archive
        def change_after_write(path, files):
            original(path, files)
            (self.build / "policy.exe").write_bytes(b"changed during staging")
        with mock.patch.object(publisher, "write_archive", side_effect=change_after_write):
            with self.assertRaisesRegex(ValueError, "output hashes|Executable hash"):
                publisher.publish(self.build, self.root)
        self.assertFalse((self.root / "dist" / config.NAME).exists())

    def test_atomic_bundle_and_no_overwrite(self):
        report = publisher.publish(self.build, self.root)
        final = self.root / "dist" / config.NAME
        self.assertEqual({p.name for p in final.iterdir()}, {config.NAME, config.NAME + ".zip", "package-review.json", "support"})
        self.assertEqual(Path(report["archive"]).parent, final)
        with zipfile.ZipFile(report["archive"]) as archive:
            self.assertEqual(set(archive.namelist()), {"Data3.pak", "winmm.dll", "HarranPlus.asi"})
            self.assertEqual(len(archive.infolist()), 3)
            self.assertEqual(archive.comment, publisher.archive_notice(self.root))
            self.assertFalse(any(name.endswith(".log") or "/evidence/" in name for name in archive.namelist()))
        before = config.digest(Path(report["archive"]))
        with self.assertRaises(FileExistsError):
            publisher.publish(self.build, self.root)
        self.assertEqual(config.digest(Path(report["archive"])), before)

    def test_three_payload_zip_rejects_extra_or_wrapped_members(self):
        payloads = {name: (self.build / source).read_bytes() for name, source in config.PAYLOADS.items()}
        for changed in ({**payloads, "README.txt": b"extra"}, {"bundle/" + k: v for k, v in payloads.items()}):
            with self.assertRaisesRegex(ValueError, "exactly three"):
                publisher.write_archive(self.root / "bad.zip", changed)
        self.assertFalse((self.root / "bad.zip").exists())

    def test_existing_legacy_zip_is_preserved(self):
        dist = self.root / "dist"
        dist.mkdir()
        archive = dist / (config.NAME + ".zip")
        archive.write_bytes(b"existing")
        with self.assertRaises(FileExistsError):
            publisher.publish(self.build, self.root)
        self.assertEqual(archive.read_bytes(), b"existing")

    def test_same_version_can_be_published_separately_without_replacing_a_release(self):
        original = publisher.publish(self.build, self.root)
        separate = publisher.publish(self.build, self.root, by_build=True)
        digest = config.digest(self.build / "validation.json")[:16]
        archive = self.root / "dist" / digest / config.NAME / (config.NAME + ".zip")
        self.assertEqual(Path(separate["archive"]), archive)
        with self.assertRaises(FileExistsError):
            publisher.publish(self.build, self.root, by_build=True)
        self.assertEqual(config.metadata(archive), original["archive_digest"])
        self.assertEqual(config.metadata(original["archive"]), original["archive_digest"])

    def test_editing_readme_does_not_affect_snapshot_or_publish(self):
        readme = self.root / "README.md"
        readme.write_text("Any custom notes 0.1.0\n", encoding="utf-8")
        self.assertNotIn("README.md", config.source_snapshot(self.root))
        report = publisher.publish(self.build, self.root)
        self.assertEqual(report["status"], "passed")
        readme.write_text("", encoding="utf-8")
        separate = publisher.publish(self.build, self.root, by_build=True)
        self.assertEqual(separate["status"], "passed")

    def test_corrupt_archive_and_publish_race_cannot_replace_release(self):
        original = publisher.write_archive
        def corrupt(path, files):
            original(path, files)
            path.write_bytes(b"truncated zip")
        with mock.patch.object(publisher, "write_archive", side_effect=corrupt):
            with self.assertRaises(zipfile.BadZipFile):
                publisher.publish(self.build, self.root)
        self.assertFalse((self.root / "dist" / config.NAME).exists())
        def competing_publisher(path, files):
            original(path, files)
            final = self.root / "dist" / config.NAME
            final.mkdir()
            (final / "old.txt").write_bytes(b"another completed release")
        with mock.patch.object(publisher, "write_archive", side_effect=competing_publisher):
            with self.assertRaises(FileExistsError):
                publisher.publish(self.build, self.root)
        self.assertEqual((self.root / "dist" / config.NAME / "old.txt").read_bytes(), b"another completed release")

    def test_json_duplicate_keys_rejected(self):
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            publisher.unique_json(b'{"exit_code":1,"exit_code":0}')


class RunnerTests(unittest.TestCase):
    def test_spawn_error_timeout_nonzero_and_success_have_records(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name, command, timeout, success in (
                ("ok", [sys.executable, "-B", "-c", "print('actual subprocess')"], 10, True),
                ("failed", [sys.executable, "-B", "-c", "raise SystemExit(7)"], 10, False),
                ("timeout", [sys.executable, "-B", "-c", "import time; time.sleep(2)"], 0.05, False),
                ("missing", [str(root / "missing.exe")], 10, False),
            ):
                with self.subTest(name=name):
                    job = {"name": name, "kind": "python-test", "command": command, "cwd": str(root), "inputs": [], "outputs": []}
                    record = builder.execute(job, root, dict(os.environ), "a" * 32, "b" * 64, timeout)
                    self.assertEqual(record["status"] == "passed", success)
                    log = root / record["log"]
                    self.assertEqual(record["log_sha256"], config.digest(log))
                    self.assertIn(b"DAWNSHIFT_END", log.read_bytes())

    def test_required_plan_includes_production_and_private_inert_suites(self):
        with tempfile.TemporaryDirectory() as temp:
            names = {job["name"] for job in config.command_plan(ROOT, Path(temp), Path(temp) / "game", sys.executable)}
        required = {"compile-policy", "run-policy", "run-transaction_lifecycle_tests", "run-inventory", "run-box-items-optimized", "run-uv-runtime", "run-session-timing",
                    "run-stamina-minhook", "run-pickup-small-stack", "test-stack-artifact", "test-skill-artifact",
                    "run-skill-registers", "run-skill-registers-optimized", "run-inert-completion", "run-inert-inventory-seeded-positive", "run-inert-stamina-wrong-target"}
        self.assertTrue(required <= names)


if __name__ == "__main__":
    unittest.main(verbosity=2)
