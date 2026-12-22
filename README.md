# HarranPlus

> **Nexus Mods:** [HarranPlus - Auto-Loot and Night Mode Buffs](https://www.nexusmods.com/dyinglight/mods/1844?tab=description)

## Features

### All-Day
- **10m Auto-Pickup:** Drops, corpses, containers, collectables, instant-use food, and recoverable arrows/bolts (pauses when full).
- **Grab Control:** Reduced grabs and bites from all enemies.
- **Auto HP Regen:** 2s delay after damage, then 20%/s regen.
- **Grappling Hook:** 75m range, 3 daytime charges, 3x recharge speed.
- **Flashlight:** 1.5x brightness & range, 1.25x beam width.
- **Looting & Crafting:** 1/3 search/open time, instant craft, relaxed lockpicking.
- **Combat & Capacity:** 5x kick base damage, 5x ammo cap, 3x backpack slots.

### Night Mode (20:00 – 07:00)
- **1.5x Movement & Sprint Speed**
- **Full Health Lock**
- **Zero Cost:** No melee stamina drain, no weapon durability loss, unlimited grapple, and no ammo/throwable/booster consumption.
- **UV Flashlight:** 3x duration & recharge speed, 1.25x suppression.

## Installation

1. Download and extract the latest release.
2. Copy **`HarranPlus.asi`** and **`winmm.dll`** into your game directory (the same folder as **`DyingLightGame.exe`**).
3. Open the **`DW\`** folder (**`Steam\steamapps\common\Dying Light\DW\`**) and back up your existing **`Data3.pak`** (rename to **`Data3.pak.bak`** or move it).
4. Copy **`Data3.pak`** into **`DW\`**.
5. Run the game! You should see *"You are playing a modified version"* on the main menu.

## Uninstallation

Delete **`HarranPlus.asi`**, **`winmm.dll`**, and **`DW\Data3.pak`**, then restore your **`Data3.pak`** backup.

*For Steam Dying Light 1.55 x64 · Single-player only.*

---

## Prerequisites

- **OS**: Windows x64
- **Python**: Python 3.11+ (standard library only; no `pip` packages required)
- **Zig**: Download **Zig 0.15.2 (`x86_64-windows`)** and extract it to:
  ```text
  toolchain/zig-x86_64-windows-0.15.2/zig.exe
  ```
  *(Not bundled in the source archive; path is configured in `tools/dawnshift_config.py`.)*
- **Clean Game Files (Read-Only)**: A local **Steam Dying Light 1.55 x64** installation. The build script verifies pinned SHA-256 hashes of `DW/Data0.pak`, `DW_DLC17/DataDLC17_0.pak`, `gamedll_x64_rwdi.dll`, and `engine_x64_rwdi.dll` without launching or modifying the game.

## Repository Structure

```text
.
├── src/
│   ├── policy/          # Compile-time gameplay constants (FixedRules) & release scope metadata
│   ├── runtime/         # Native x64 hooks, signature guards, assembly stubs, pickup & grab pipelines
│   └── resources/       # Reference patched .scr / .xml assets packed into Data3.pak
├── tests/               # Offline C++ unit tests, synthetic native host tests, UAL scenarios & release gates
├── tools/               # Self-contained Python build, resource patcher, verification & packaging scripts
└── third_party/         # Pinned upstream MinHook 1.3.4 and Ultimate ASI Loader 9.7.0
```

### Quick Modification Pointers

- **Gameplay rules & tuning**: `src/policy/policy_core.hpp` (`FixedRules`), `src/policy/policy_core.cpp`, `src/runtime/volatile_grab_hooks.cpp`, `src/runtime/pickup_hooks.hpp`
- **Native offsets, guards & hooks**: `src/runtime/addresses.hpp` and `src/runtime/*_hooks.cpp`
- **`Data3.pak` script patches**: `tools/build_resources.py` (pass `--legacy-output` if regenerating `src/resources/`)
- **Build targets, test plan & version**: `tools/dawnshift_config.py`

## Build & Package

Run from the repository root. `--output` must be a **new directory outside `--game-dir`**.

### 1. Full Offline Build & Verification

Compiles `HarranPlus.asi`, builds `Data3.pak`, extracts `winmm.dll`, and executes the entire offline test suite (unit, native host, real Ultimate ASI Loader scenarios, resource checks, and release gates):

```powershell
python tools/build_dawnshift.py --game-dir "C:\Program Files (x86)\Steam\steamapps\common\Dying Light" --output build/dev
```

### 2. Package Release Bundle

Validates `build/dev/validation.json` against the current source snapshot and atomically creates the flat 3-file release archive (`HarranPlus.asi`, `winmm.dll`, `Data3.pak`) under `dist/`:

```powershell
python tools/package_dawnshift.py --build build/dev --by-build
```

### 3. Quick Release-Gate Tests Only

```powershell
python -m unittest discover -s tests/dawnshift_release -p "test_*.py" -v
```

## Third-Party Licenses

- **Ultimate ASI Loader 9.7.0** by ThirteenAG — MIT License (`third_party/ultimate-asi-loader-9.7.0/LICENSE.txt`, shipped as `winmm.dll`)
- **MinHook 1.3.4** by Tsuda Kageyu — BSD 2-Clause License (`third_party/minhook-1.3.4/LICENSE.txt`, with local disable-thread-IP fix)
