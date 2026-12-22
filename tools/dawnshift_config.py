"""Versioned release inputs and the mandatory offline command plan.

Keep additions here explicit: the publisher reconstructs this plan, rather than
trusting a list of commands supplied by validation.json.
"""
import hashlib
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERSION = "1.0.0"
PROFILE = "release"
NAME = "HarranPlus-" + VERSION
RUNTIME_LOGGING = "disabled"
SCHEMA_VERSION = 2
RUNTIME_BASELINE = "HarranPlus " + VERSION
RELEASE_BASELINE = "HarranPlus " + VERSION
GAME_VERSION = "Steam Dying Light 1.55 x64"
RESOLUTION = {
    "resolved_ids": ["inventory-wallet-binding", "pickup-receipt-quarantine", "unknown-lifecycle-guards",
                     "history-reclamation", "module-initialization-isolation", "release-evidence-gate", "resource-output-isolation",
                     "pause-preserves-day-regen", "phase-preserves-grab-timers",
                     "ordinary-snack-pickup", "collectable-receipt-order", "passive-world-transition",
                     "pickup-dispatch-deadline",
                     "movement-interruption-timers", "full-hp-between-ticks", "explicit-pause-grab-timers",
                     "defer-pickup-history", "open-container-eligibility", "full-inventory-backoff", "report-lock-retry"],
    "resolution_scope": "source-and-offline-regressions; not in-game acceptance",
    "excluded_free_arrows": False,
    "excluded_third_party": True,
    "night_movement_multiplier": 1.5,
    "night_movement_scope": ["ordinary-forward", "ordinary-backward", "ordinary-strafe", "sprint"],
}
LOADER_VERSION = "9.7.0"
LOADER_SHA = "6203c5a0ba1f8c5c77c7c12c33be178a5057063ef1da265eb0a546495c6e6a4e"
LOADER_COMMIT = "f9f6ccf4723f42be4bf6e051a82d2ec44b29c9fc"
LOADER_DIRECTORY = "third_party/ultimate-asi-loader-" + LOADER_VERSION
LOADER_URL = "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v9.7.0/Ultimate-ASI-Loader_x64.zip"
ZIG = "toolchain/zig-x86_64-windows-0.15.2/zig.exe"
BASE_SHA = "cea7ae7c024e9fcbd1f3ad71db3d80caf69a84bcaad0024455420729e92f01ec"
DLC_SHA = "e72ad259d275341d798cf3fe6fbb5c8497daa655cfefa2323705e1c5b29c8106"
GAME_INPUTS = {
    "DW/Data0.pak": BASE_SHA,
    "DW_DLC17/DataDLC17_0.pak": DLC_SHA,
    "gamedll_x64_rwdi.dll": "59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa",
    "engine_x64_rwdi.dll": "4e4fb486758ffeffa8970d8b1cce9216bcb9b0a7026f6ef844ebd4fa753c2633",
}
ASI_EXPORTS = ("CustomGameplayModuleState", "CustomGameplayReadDiagnostics", "CustomGameplayShutdown", "InitializeASI")
PAYLOADS = {"HarranPlus.asi": "HarranPlus.asi", "winmm.dll": "winmm.dll", "Data3.pak": "Data3.pak"}
PAK_MEMBERS = tuple(sorted([
    "data/scripts/difficultyparams.scr", "data/scripts/minigames/lockpickminigame.scr",
    "data/skills/common_skills.xml", "data/skills/default_levels.xml", "data/skills/stamina_skills.xml",
] + ["data/scripts/inventory/" + name + ".scr" for name in (
    "inventory_event", "inventory_gaas", "inventory_gaas_2",
    "inventory_gen", "inventory_gen_dlc47", "inventory_gen_dlc62",
    "inventory_gen_dlc64", "inventory_gen_dlc65", "inventory_gen_dlc66",
    "inventory_special", "inventory_test",
)]))
SCENARIOS = {
    "standalone-asi": (True, False, ""),
    "coexisting-asi": (True, True, ""),
    "plugin-directory": (True, True, "plugins"),
    "loader-alone": (False, False, ""),
    "duplicate-asi": (True, False, ""),
}
MINHOOK_UNITS = ("buffer", "hook", "trampoline", "hde/hde64")
NATIVE_UNITS = ("dll_entry", "version_guard", "night_probe", "game_bindings", "game_hooks",
                "equipment_hooks", "craft_hooks", "pickup_hooks", "combat_hooks", "inventory_hooks",
                "rope_baseline", "stamina_hooks", "volatile_grab_hooks")
TOOL_SOURCES = (
    "tools/build_dawnshift.py", "tools/package_dawnshift.py", "tools/build_resources.py",
    "tools/dawnshift_config.py", "tools/pe_inspect.py", "tools/x64_decode.py",
    "tools/check_pickup_stack.py", "tools/check_skill_abi.py", "tools/check_regen_native.py",
)


def digest(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def metadata(path):
    path = Path(path)
    return {"bytes": path.stat().st_size, "sha256": digest(path)}


def source_snapshot(root=ROOT):
    root = Path(root)
    paths = set()
    for folder in ("src", "third_party/minhook-1.3.4/src", "third_party/minhook-1.3.4/include"):
        paths.update(p for p in (root / folder).rglob("*") if p.is_file() and "__pycache__" not in p.parts)
    # Include all test source/header files, including future root/module tests;
    # exclude compiler caches and generated evidence/executables.
    for directory, folders, names in os.walk(root / "tests"):
        folders[:] = sorted(folder for folder in folders if "cache" not in folder.lower())
        for name in names:
            path = Path(directory) / name
            if path.suffix.lower() in {".cpp", ".hpp", ".h", ".s", ".py", ".ps1"}:
                paths.add(path)
    for name in (*TOOL_SOURCES, "third_party/minhook-1.3.4/LICENSE.txt",
                 LOADER_DIRECTORY + "/LICENSE.txt", LOADER_DIRECTORY + "/Ultimate-ASI-Loader_x64.zip"):
        paths.add(root / name)
    return {p.relative_to(root).as_posix(): digest(p) for p in sorted(paths)}


def runtime(*units):
    return ["src/runtime/" + unit + ".cpp" for unit in units]


# Each tuple is (name, sources, uses_minhook, linker_flags, run_cases).
# Run-case tokens expand only to pinned original files or this build's ASI.
# Root-module regressions are explicit and versioned; there is deliberately no
# CLI switch to skip mandatory tests.
ROOT_MODULE_TESTS = (
    ("root-lifecycle", ["tests/asi/lifecycle_tests.cpp"], False, [],
     [(case, [case]) for case in ("success", "pin-failure", "thread-failure", "identity-failure", "instruction-failure",
       "core-failure", "pickup-failure", "volatile-grab-failure", "craft-guard", "equipment-guard", "craft-install", "inventory-install",
       "early-reset-failure", "duplicate", "shutdown-race", "stop-retry", "startup-cleanup-retry")] +
     [("startup-cleanup-shutdown", ["startup-cleanup-retry", "shutdown"]), ("legacy", ["legacy", "{legacy}"])]),
    ("inventory-lifecycle", ["tests/inventory/inventory_lifecycle_tests.cpp", "src/runtime/game_bindings.cpp", "src/runtime/night_probe.cpp"], False, [],
     [(case, [case]) for case in ("success", "opening-conflict", "opening-target-conflict",
       "engine-missing", "engine-identity", "game-identity", "pin-failure", "initialize-failure",
       "cleanup-failure", "disable-retry", "remove-retry", "inflight-retry")]
     + [(case + "-" + str(index), [case, str(index)]) for case in ("create-failure", "enable-failure") for index in range(5)]),
)


def native_tests():
    binding = runtime("game_bindings", "night_probe")
    loot = runtime("game_bindings", "game_hooks", "night_probe", "version_guard", "rope_baseline") + [
        "src/runtime/rope_debit_stub.S", "src/policy/policy_core.cpp"]
    tests = [
        ("policy", ["tests/policy/policy_tests.cpp", "src/policy/policy_core.cpp"], False, [], [("", [])]),
        ("night-probe", ["tests/native/night_probe_tests.cpp"] + runtime("night_probe"), False, [], [("", [])]),
        ("game-bindings", ["tests/native/game_bindings_tests.cpp"] + runtime("game_bindings"), False, [], [("", [])]),
        ("night-movement", ["tests/night-movement/runtime.cpp", "tests/night-movement/sprint_bridge.S",
          "src/runtime/rope_debit_stub.S"] + runtime("game_bindings", "night_probe", "rope_baseline"), True, [], [("", [])]),
        ("night-movement-optimized", ["tests/night-movement/runtime.cpp", "tests/night-movement/sprint_bridge.S",
          "src/runtime/rope_debit_stub.S"] + runtime("game_bindings", "night_probe", "rope_baseline"), True, ["-Os"], [("", [])]),
        ("minhook-disable", ["tests/night-movement/minhook_disable.cpp"], True, [], [("", [])]),
        ("movement-lifecycle", ["tests/night-movement/lifecycle.cpp", "src/runtime/rope_debit_stub.S"] +
          runtime("game_bindings", "night_probe", "rope_baseline"), False, [],
          [(case,[case]) for case in ("disable-order", "inflight", "remove-retry", "startup-failure")]),
        ("rope-bridge", ["tests/native/rope_bridge_tests.cpp", "tests/native/rope_bridge_tests.S", "src/runtime/rope_debit_stub.S"], False, [], [("", [])]),
        ("rope-baseline", ["tests/completion/rope_baseline_tests.cpp"] + runtime("rope_baseline", "game_bindings"), False, [], [("", [])]),
        ("version-guard", ["tests/native/version_guard_tests.cpp"] + runtime("version_guard", "night_probe"), False, ["-lbcrypt"], [("", [])]),
        ("abi", ["tests/native/plugin_smoke.cpp"], False, ["-municode"], [("", ["{asi}"])]),
        ("inventory", ["tests/inventory/inventory_tests.cpp"] + binding + runtime("version_guard"), True, ["-lbcrypt"], [("", [])]),
    ]
    for name in ("pickup_parent_tests", "transaction_lifecycle_tests"):
        tests.append((name, ["tests/loot/implementation/parent/" + name + ".cpp"] + loot, True, ["-lbcrypt"], [("", [])]))
    tests.append(("session-timing", ["tests/session/timing.cpp", "tests/session/health.cpp", "tests/session/grab.cpp",
        "src/runtime/rope_debit_stub.S", "src/runtime/volatile_grab_compare.S"] + binding +
        runtime("version_guard", "rope_baseline", "inventory_hooks", "equipment_hooks", "craft_hooks", "combat_hooks", "stamina_hooks"),
        True, ["-Os", "-municode", "-lbcrypt"], [("", ["{game}"])]))
    for name, optimization in (("pickup-scheduler", "-O0"), ("pickup-scheduler-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/scheduler.cpp"] + loot, True,
                      [optimization, "-lbcrypt"], [("", [])]))
    for name, optimization in (("pickup-cadence", "-O0"), ("pickup-cadence-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/cadence.cpp"] + loot, True,
                      [optimization, "-lbcrypt"], [("", [])]))
    tests.append(("uv-pure", ["tests/combat/pure.cpp"], False, [], [("", [])]))
    for name, path in (
        ("uv-runtime", "tests/combat/runtime_guards.cpp"), ("uv-abi", "tests/combat/stub_abi.cpp"),
        ("uv-deferred-kick", "tests/combat/deferred_kick.cpp"), ("uv-visual", "tests/uv/uv_visual_identity.cpp"),
        ("stamina-runtime", "tests/stamina/runtime.cpp"), ("stamina-abi", "tests/stamina/stub_abi.cpp"),
        ("stamina-zero-debit", "tests/stamina/zero_debit.cpp"), ("stamina-minhook", "tests/stamina/minhook_regression.cpp"),
    ):
        tests.append((name, [path] + binding, True, [], [("", [])]))
    tests.extend([
        ("inert-core", ["tests/native/inert_hook_tests.cpp"] + runtime("version_guard", "night_probe", "game_bindings", "game_hooks", "rope_baseline") + ["src/runtime/rope_debit_stub.S"], True, ["-municode", "-lbcrypt"], [("", ["{game}"])]),
        ("inert-aux", ["tests/native/inert_aux_tests.cpp"] + runtime("version_guard", "night_probe", "game_bindings", "equipment_hooks", "craft_hooks"), True, ["-municode", "-lbcrypt"], [("", ["{game}"])]),
        ("inert-completion", ["tests/completion/inert_completion_tests.cpp"] + runtime(*NATIVE_UNITS[1:]) + ["src/runtime/rope_debit_stub.S", "src/runtime/volatile_grab_compare.S"], True, ["-municode", "-lbcrypt"], [("", ["{game}", "{engine}"])]),
        ("inert-inventory", ["tests/inventory/inert_inventory_tests.cpp"] + binding + runtime("version_guard"), True, ["-municode", "-lbcrypt"], [(case, ["{game}", "{engine}", case]) for case in ("unresolved-negative", "seeded-positive")]),
        ("inert-uv", ["tests/combat/inert.cpp"] + binding + runtime("combat_hooks", "version_guard"), True, ["-municode", "-lbcrypt"], [("", ["{game}"])]),
        ("inert-stamina", ["tests/stamina/inert.cpp"] + binding + runtime("stamina_hooks", "version_guard"), True, ["-municode", "-lbcrypt"], [(case, ["{game}", "{engine}", case]) for case in ("positive", "wrong-target", "wrong-caller")]),
    ])
    tests.extend([
        ("pickup-small-stack", ["tests/stack/pickup.cpp"] + loot, True, ["-Os", "-lbcrypt"], [("", [])]),
    ])
    for name, optimization in (("skill-registers", "-O0"), ("skill-registers-optimized", "-Os")):
        tests.append((name, ["tests/skill-abi/runtime.cpp", "tests/skill-abi/call.S", "src/runtime/rope_debit_stub.S"] +
                      runtime("game_bindings", "night_probe", "rope_baseline", "version_guard"), True,
                      [optimization, "-municode", "-lbcrypt"], [("", ["{game}"])]))
    for name, optimization in (("night-fix", "-O0"), ("night-fix-optimized", "-Os")):
        tests.append((name, ["tests/night-fix/runtime.cpp", "tests/night-fix/throw_call.S", "src/runtime/rope_debit_stub.S"] +
                      runtime("game_bindings", "night_probe", "rope_baseline"), True, [optimization], [("", [])]))
    for name, optimization in (("night-health", "-O0"), ("night-health-optimized", "-Os")):
        tests.append((name, ["tests/night-health/runtime.cpp", "src/runtime/rope_debit_stub.S"] +
                      runtime("game_bindings", "night_probe", "rope_baseline", "version_guard"), True,
                      [optimization, "-municode", "-lbcrypt"], [("", ["{game}"])]))
    for name, optimization in (("pickup-local", "-O0"), ("pickup-local-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/local_targets.cpp"] + loot, True, [optimization, "-lbcrypt"], [("", [])]))
    tests.append(("pickup-recovered-projectiles", ["tests/autoloot/recovered_projectiles.cpp"] + loot, True,
                  ["-Os", "-lbcrypt"], [("", [])]))
    for name, optimization in (("pickup-search", "-O0"), ("pickup-search-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/search_containers.cpp"] + loot, True,
                      [optimization, "-lbcrypt", "-municode"], [("", ["{game}"])]))
    for name, optimization in (("pickup-many", "-O0"), ("pickup-many-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/many_targets.cpp"] + loot, True, [optimization, "-lbcrypt"], [("", [])]))
    for name, optimization in (("volatile-grab", "-O0"), ("volatile-grab-optimized", "-Os")):
        tests.append((name, ["tests/volatile-grab/native_host.cpp", "src/runtime/volatile_grab_compare.S"] +
                      runtime("version_guard", "game_bindings", "night_probe"), True,
                      [optimization, "-lbcrypt", "-municode"], [("", ["{game}"])]))
    for name, optimization in (("volatile-grab-abi", "-O0"), ("volatile-grab-abi-optimized", "-Os")):
        tests.append((name, ["tests/volatile-grab/abi.cpp", "src/runtime/volatile_grab_compare.S"] +
                      runtime("game_bindings"), True, [optimization], [("", [])]))
    for name, optimization in (("box-items", "-O0"), ("box-items-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/box_items.cpp"] + loot, True,
                      [optimization, "-lbcrypt", "-municode"], [("", ["{game}"])]))
    tests.append(("pickup-burst-mixed", ["tests/autoloot/burst_mixed.cpp"] + loot, True,
                  ["-Os", "-lbcrypt", "-municode"], [("", ["{game}"])]))
    for name, optimization in (("identity-native", "-O0"), ("identity-native-optimized", "-Os")):
        tests.append((name, ["tests/autoloot/identity_native.cpp"] + runtime("game_bindings"),
                      False, [optimization, "-lbcrypt", "-municode"], [("", ["{game}", "{engine}"])]))
    tests.extend(ROOT_MODULE_TESTS)
    return tests


def command_plan(root, destination, game_dir, python):
    root, destination, game_dir = map(lambda p: Path(p).resolve(), (root, destination, game_dir))
    zig = str(root / ZIG)
    jobs = []

    def add(name, kind, command, outputs=(), inputs=(), cwd=None):
        jobs.append({"name": name, "kind": kind, "command": list(map(str, command)),
                     "cwd": str(cwd or root), "outputs": list(map(str, outputs)), "inputs": list(map(str, inputs))})

    objects = []
    for unit in MINHOOK_UNITS:
        obj = destination / ("minhook_" + unit.replace("/", "_") + ".o")
        add(obj.stem, "compile", [zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-Oz", "-ffunction-sections",
                                 "-fdata-sections", "-fno-sanitize=alignment", "-c",
                                 "third_party/minhook-1.3.4/src/" + unit + ".c", "-o", obj], [obj])
        objects.append(str(obj))
    runtime_objects = []
    runtime_compile_flags = [
        zig, "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-fms-extensions", "-Oz", "-g",
        "-fno-exceptions", "-fno-rtti", "-ffunction-sections", "-fdata-sections",
        "-Wall", "-Wextra", "-Wshadow", "-Wnull-dereference", "-Wno-cast-function-type-mismatch", "-c",
    ]
    for unit in NATIVE_UNITS:
        obj = destination / ("rt_" + unit + ".o")
        add("compile-rt-" + unit, "compile", runtime_compile_flags + ["src/runtime/" + unit + ".cpp", "-o", obj], [obj])
        runtime_objects.append(str(obj))
    for asm_unit in ("rope_debit_stub", "volatile_grab_compare"):
        obj = destination / ("rt_" + asm_unit + ".o")
        add("compile-rt-" + asm_unit, "compile", [zig, "cc", "-target", "x86_64-windows-gnu", "-c",
                                                  "src/runtime/" + asm_unit + ".S", "-o", obj], [obj])
        runtime_objects.append(str(obj))
    asi = destination / "HarranPlus.asi"
    # Link shipped ASI without -g so lld-link enables -OPT:REF and drops unused Zig compiler_rt (~111 KB).
    add("compile-asi", "compile", [zig, "cc", "-target", "x86_64-windows-gnu", "-Oz", "-shared",
        "-Wl,--gc-sections"] + runtime_objects + objects + ["-lbcrypt", "-o", asi], [asi], runtime_objects + objects)
    symbols_asi = destination / "HarranPlus.symbols.asi"
    add("compile-asi-symbols", "compile", [zig, "cc", "-target", "x86_64-windows-gnu", "-Oz", "-g", "-shared",
        "-Wl,--gc-sections"] + runtime_objects + objects + ["-lbcrypt", "-o", symbols_asi],
        [symbols_asi, symbols_asi.with_suffix(".pdb")], runtime_objects + objects)
    flags = [zig, "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O0", "-UNDEBUG", "-fms-extensions", "-Wall", "-Wextra", "-Wno-cast-function-type-mismatch"]
    legacy = destination / "LegacyProbe.dll"
    add("compile-legacy-probe", "compile", flags + ["-shared", "tests/asi/legacy_probe.cpp", "-o", legacy], [legacy])
    tokens = {"{asi}": str(asi), "{legacy}": str(legacy), "{game}": str(game_dir / "gamedll_x64_rwdi.dll"), "{engine}": str(game_dir / "engine_x64_rwdi.dll")}
    tokens["{log-output}"] = str(destination / "runtime-log-fixtures")
    for name, sources, hooks, links, cases in native_tests():
        exe = destination / (name + ".exe")
        deps = objects if hooks else []
        add("compile-" + name, "compile", flags + sources + deps + links + ["-o", exe], [exe], deps)
        for case, arguments in cases:
            args = [tokens.get(arg, arg) for arg in arguments]
            inputs = [tokens[arg] for arg in arguments if arg in tokens and arg != "{log-output}"]
            add("run-" + name + ("-" + case if case else ""), "run", [exe] + args, inputs=inputs)
    stack_host = destination / "stack-artifact-host.exe"
    add("compile-stack-artifact-host", "compile", flags + ["tests/stack/artifact_host.cpp", "-municode", "-Os", "-o", stack_host], [stack_host])
    stack_report = destination / "stack-artifact-check.json"
    add("test-stack-artifact", "python-test", [python, "-B", root / "tools/check_pickup_stack.py", "--asi", asi, "--symbols-asi", symbols_asi, "--host", stack_host, "--report", stack_report],
        [stack_report], [asi, symbols_asi, symbols_asi.with_suffix(".pdb"), stack_host])
    skill_host = destination / "skill-artifact-host.exe"
    add("compile-skill-artifact-host", "compile", flags + ["tests/skill-abi/artifact_host.cpp", "tests/skill-abi/call.S", "-municode", "-Os", "-o", skill_host], [skill_host])
    skill_report = destination / "skill-artifact-check.json"
    add("test-skill-artifact", "python-test", [python, "-B", root / "tools/check_skill_abi.py", "--asi", asi, "--symbols-asi", symbols_asi, "--game", tokens["{game}"],
        "--host", skill_host, "--report", skill_report], [skill_report, skill_report.with_suffix(".getter.bin")],
        [asi, symbols_asi, symbols_asi.with_suffix(".pdb"), skill_host, tokens["{game}"]])
    # Source-built private host only: same basename admits the real shipped ASI
    # initialization; game/engine are mapped with DONT_RESOLVE_DLL_REFERENCES.
    startup_host = destination / "DyingLightGame.exe"
    add("compile-native-startup-host", "compile", flags + ["tests/logging/native_startup_host.cpp", "-municode", "-Wl,--stack,1048576", "-o", startup_host], [startup_host])
    add("run-native-startup-host", "run", [startup_host, tokens["{game}"], tokens["{engine}"], asi, destination / "native-startup-fixture"], inputs=[tokens["{game}"], tokens["{engine}"], asi])
    host, peer = destination / "loader_host.exe", destination / "PeerProbe.asi"
    add("compile-loader-host", "compile", flags + ["-municode", "tests/asi/loader_host.cpp", "-lwinmm", "-o", host], [host])
    duplicate_host = destination / "duplicate_loader_host.exe"
    add("compile-duplicate-loader-host", "compile", flags + ["-municode", "tests/dawnshift_release/duplicate_loader_host.cpp", "-lwinmm", "-o", duplicate_host], [duplicate_host])
    add("compile-peer", "compile", flags + ["-shared", "tests/asi/peer_probe.cpp", "-o", peer], [peer])
    for name, (dawn, other, subfolder) in SCENARIOS.items():
        folder = destination / "fixtures" / (name + " space")
        inputs = [folder / "winmm.dll"]
        if dawn:
            inputs.append(folder / subfolder / "HarranPlus.asi")
        if other:
            inputs.append(folder / "scripts/PeerProbe.asi")
        if name == "duplicate-asi":
            inputs.append(folder / "scripts/SecondCopy.asi")
        add(name, "scenario", [folder / "loader_host.exe", "present" if dawn else "absent", "peer" if other else "none"], inputs=inputs, cwd=folder)
    pak = destination / "Data3.pak"
    add("build-resources", "resource", [python, "-B", root / "tools/build_resources.py", "--game-dir", game_dir, "--output", pak,
        "--report-dir", destination / "resource-report"], [pak, destination / "resource-report/change_manifest.json", destination / "resource-report/resources.diff"],
        [game_dir / "DW/Data0.pak", game_dir / "DW_DLC17/DataDLC17_0.pak"])
    add("test-resources", "python-test", [python, "-B", root / "tests/test_resources.py", "--game-dir", game_dir, "--pak", pak], inputs=[pak])
    regen_host = destination / "regen-native-host.exe"
    add("compile-regen-native", "compile", flags + ["tests/regen/native_host.cpp"] +
        runtime("version_guard", "night_probe") + ["-municode", "-Os", "-lbcrypt", "-o", regen_host], [regen_host])
    regen_report = destination / "regen-native-check.json"
    add("test-regen-native", "python-test", [python, "-B", root / "tools/check_regen_native.py",
        "--game", tokens["{game}"], "--pak", pak, "--host", regen_host, "--report", regen_report],
        [regen_report], [tokens["{game}"], pak, regen_host])
    grab_host = destination / "grab-native-host.exe"
    add("compile-grab-native", "compile", flags + ["tests/grab/native_host.cpp"] +
        runtime("version_guard", "night_probe") + ["-municode", "-Os", "-lbcrypt", "-o", grab_host], [grab_host])
    grab_report = destination / "grab-native-check.json"
    add("test-grab-native", "python-test", [python, "-B", root / "tests/grab/check_native.py",
        "--game", tokens["{game}"], "--pak", pak, "--host", grab_host, "--report", grab_report],
        [grab_report], [tokens["{game}"], pak, grab_host])
    add("test-release-gate", "python-test", [python, "-B", "-m", "unittest", "discover", "-s", str(root / "tests/dawnshift_release"), "-p", "test_*.py", "-v"])
    if len({job["name"] for job in jobs}) != len(jobs):
        raise ValueError("Duplicate command names in release configuration")
    return jobs
