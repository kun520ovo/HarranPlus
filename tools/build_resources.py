"""从当前原版资源生成可重现的最小覆盖包；不改安装、不读写存档。"""
from pathlib import Path
import argparse
import difflib
import hashlib
import json
import math
import io
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from dawnshift_config import BASE_SHA, DLC_SHA
NL = chr(10)
WS = "[ " + chr(9) + chr(13) + chr(10) + "]"
PARKOUR_COSTS = {
    "MoveSprintStaminaConsumption", "FitnessMovementUsageMul", "JumpStaminaCost",
    "KickStaminaUsage", "AirKickStaminaUsage", "WrestlingKickStaminaUsage",
    "TackleStaminaUse", "JumpAttackStaminaUsage", "ShieldAttackStaminaUsage",
    "SlideKickStaminaUsage", "SlideStaminaUsage", "VaultStaminaUsage", "DodgeStaminaUsage",
}
FORCE_PROPERTIES = {"KickBaseForceMul", "AirKickPhysicsDamage", "WrestlingKickPhysicsDamage"}
KICK_DAMAGE = {"KickBaseDamageMul", "AirKickBaseDamageMul", "WrestlingKickBaseDamageMul"}
CAMPAIGN_MODES = {"Normal", "Easy", "Hard", "Nightmare"}
AMMO_CAP_MULTIPLIER = 5
INVENTORY_CAP_MULTIPLIER = 3

class ResourceError(ValueError):
    pass

def sha(data):
    return hashlib.sha256(data).hexdigest()

def number(value):
    out = format(float(value), ".9g")
    if not math.isfinite(float(out)):
        raise ResourceError("Nonfinite generated value")
    return out

def mask(text, strings=False):
    """保持坐标的注释/字符串遮罩，避免改注释或把字符串内花括号当结构。"""
    out = list(text)
    state = "code"
    i = 0
    while i < len(text):
        c = text[i]
        nxt = text[i:i + 2]
        if state == "code":
            if nxt == "//":
                out[i:i + 2] = [" ", " "]
                state = "line"; i += 2; continue
            if nxt == "/*":
                out[i:i + 2] = [" ", " "]
                state = "block"; i += 2; continue
            if c == '"':
                state = "string"
                if strings: out[i] = " "
        elif state == "line":
            if c == NL: state = "code"
            else: out[i] = " "
        elif state == "block":
            if nxt == "*/":
                out[i:i + 2] = [" ", " "]
                state = "code"; i += 2; continue
            if c != NL: out[i] = " "
        elif state == "string":
            if strings and c != NL: out[i] = " "
            if c == chr(92) and i + 1 < len(text):
                if strings: out[i + 1] = " "
                i += 2; continue
            if c == '"': state = "code"
        i += 1
    if state in {"block", "string"}:
        raise ResourceError("Unterminated original comment/string")
    return "".join(out)

def block_end(structure, opening):
    if structure[opening] != "{": raise ResourceError("Block start mismatch")
    depth = 0
    for i in range(opening, len(structure)):
        if structure[i] == "{": depth += 1
        elif structure[i] == "}":
            depth -= 1
            if depth == 0: return i + 1
    raise ResourceError("Unterminated original block")

def item_blocks(text):
    visible, structure = mask(text), mask(text, strings=True)
    header = re.compile(r'(?m)^[ ]*Item[(]"([^"' + chr(13) + NL + r']+)"[ ]*,[ ]*(CategoryType_[A-Za-z0-9_]+)[)]')
    header = re.compile(header.pattern.replace('[ ]*', '[ ' + chr(9) + ']*'))
    for match in header.finditer(visible):
        opening = structure.find("{", match.end())
        if opening < 0 or structure[match.end():opening].strip():
            continue
        yield match.group(1), match.group(2), match.start(), block_end(structure, opening)

def apply(text, edits, changes, path):
    ordered = sorted(edits, key=lambda e: e[0])
    previous = -1
    for start, end, replacement, field, context in ordered:
        if start < previous: raise ResourceError("Overlapping edits")
        old = text[start:end]
        if old != replacement:
            changes.append({"path": path, "field": field, "context": context,
                            "before": old, "after": replacement,
                            "line": text.count(NL, 0, start) + 1})
        previous = end
    for start, end, replacement, _, _ in reversed(ordered):
        text = text[:start] + replacement + text[end:]
    return text

def edit_xml(path, text, changes):
    try: ET.fromstring("<resource>" + text + "</resource>")
    except ET.ParseError as error: raise ResourceError(f"Original XML parse failure {path}: {error}")
    edits, found = [], set()
    visible = list(text)
    for comment in re.finditer(r'<!--.*?-->', text, re.DOTALL):
        for index in range(comment.start(), comment.end()):
            if visible[index] not in {chr(10), chr(13)}: visible[index] = ' '
    visible = ''.join(visible)
    spaces = '[ ' + chr(9) + chr(13) + chr(10) + ']'
    pattern = re.compile('<(prop|effect)' + spaces + '+[^>]*/>')
    for match in pattern.finditer(visible):
        body = match.group(0)
        name_match = re.search(r'(?:n|id)' + spaces + '*=' + spaces + '*"([^"]+)"', body)
        value_match = re.search(r'(?:v|change)' + spaces + '*=' + spaces + '*"([^"]*)"', body)
        if not name_match or not value_match: continue
        name, value = name_match.group(1), value_match.group(1)
        field = name
        new = None
        if path.endswith("default_levels.xml") and match.group(1) == "prop":
            found.add(name)
            if name == "InfiniteFitness": new = "1"
            elif name == "SearchDurationMul": new = number(float(value) / 3)
            elif name == "HealthRegenerationTimeToMaxMul": new = "1"
            elif name in PARKOUR_COSTS: new = "0"
            elif name in KICK_DAMAGE: new = number(float(value) * 5)
            elif name.startswith("MaxAmmo") and re.fullmatch(r'[0-9]+(?:[.][0-9]+)?', value): new = number(float(value) * AMMO_CAP_MULTIPLIER)
            elif name == "InventorySize": new = number(float(value) * INVENTORY_CAP_MULTIPLIER)
            elif name == "ThrowHookRopeLength": new = number(float(value) * 3)
            elif name == "RopeMaxEnergy": new = "3"
            elif name == "RopeEnergyRegenTime": new = "8"
            elif name == "GrapplingHookCooldown": new = "0"
            elif name == "HealthRegenerationMaxLevel": new = "-1"
            # The native gate skips when delay >= timeSinceDamage. Damage can
            # reset the timer to exactly zero on every frame, so zero still
            # starves regeneration. A finite negative threshold admits zero
            # without adding healing, changing the rate, or editing the timer.
            elif name == "HealthRegenerationDelay": new = "-1"
            elif name == "HealthRegenerationTimeToMax": new = "5"
            # Original new-grab eligibility compares its uniform random value
            # with this player skill (id330). Keep AI timing/actions unchanged.
            elif name == "EnemyGrabChance":
                if float(value) != 1.0: raise ResourceError("Original EnemyGrabChance baseline changed")
                new = "0.5"
            elif name in {"HarmfulHeight", "AmortizedHarmfulHeight"}: new = "1000000"
            elif name in {"LethalHeight", "AmortizedLethalHeight"}: new = "2000000"
        elif path.endswith("common_skills.xml") and match.group(1) == "effect":
            if name == "InventorySize": new = number(float(value) * INVENTORY_CAP_MULTIPLIER)
            elif name in {"RopeMaxEnergy", "HealthRegenerationMaxLevel"}: new = "0"
        elif path.endswith("stamina_skills.xml") and match.group(1) == "effect":
            if name in PARKOUR_COSTS: new = "0"
        if new is not None:
            start = match.start() + value_match.start(1)
            edits.append((start, match.start() + value_match.end(1), new, field, match.group(1)))
    result = apply(text, edits, changes, path)
    if path.endswith("default_levels.xml"):
        required = {"ThrowHookRopeLength", "RopeMaxEnergy", "RopeEnergyRegenTime", "HealthRegenerationDelay", "InventorySize", "KickBaseDamageMul", "EnemyGrabChance"}
        if not required <= found: raise ResourceError("Required original property missing: " + ",".join(sorted(required - found)))
        # 装备快捷槽保持原版默认 4 格：游戏内 4 方向快捷转盘硬编码仅识别前 4 格，扩到 8 格会导致新制作的投掷物/爆炸物自动塞入不可用的后 4 格。
        additions = {"InfiniteFitness": "1", "SearchDurationMul": "0.333333333", "HealthRegenerationTimeToMaxMul": "1"}
        for name, value in additions.items():
            if name in found: continue
            # 名称分别由原common技能或真实1040项注册表确认，非猜测字段。
            offset = result.find(">") + 1
            line = NL + '    <prop n="' + name + '" v="' + value + '"/>'
            result = result[:offset] + line + result[offset:]
            changes.append({"path": path, "field": name, "context": "verified_registered_property", "before": None, "after": value, "line": 2})
    ET.fromstring("<resource>" + result + "</resource>")
    return result

def edit_inventory(path, text, changes):
    edits = []
    for name, category, start, end in item_blocks(text):
        body = text[start:end]
        visible = mask(body)
        depths, depth = [], 0
        for char in mask(body, strings=True):
            depths.append(depth)
            if char == '{': depth += 1
            elif char == '}': depth -= 1
        is_protected = re.search(r'ItemType[(]ItemType_(QuestItem|UseTrigger|SurvivorPack)[)]', visible) is not None
        if is_protected or category in {"CategoryType_Collectable", "CategoryType_Cash", "CategoryType_Voucher", "CategoryType_ItemBundle", "CategoryType_SurvivorPack"}:
            continue
        cap_pattern = r'MaxAmmoCount[(]([0-9]+)[)][ ' + chr(9) + ']*;'
        for match in re.finditer(cap_pattern, visible):
            if depths[match.start()] != 1: continue
            value = int(match.group(1))
            if value <= 0: continue
            if value * AMMO_CAP_MULTIPLIER > 2147483647: raise ResourceError('Generated item capacity exceeds int32')
            edits.append((start + match.start(1), start + match.end(1), str(value * AMMO_CAP_MULTIPLIER), "MaxAmmoCount", name))
        if name == "Special_Hook":
            matches = list(re.finditer(r'StaminaUsage[(]([0-9.]+)[)][ ]*;', visible))
            if len(matches) != 1: raise ResourceError("Special_Hook exact stamina cost missing")
            match = matches[0]
            if not math.isclose(float(match.group(1)), 0.8): raise ResourceError("Unsupported original grappling per-use cost")
            # 实际rope消耗含context/preset修饰，归一化在原生debit绑定处完成，不覆写原武器属性。
            pass
    return apply(text, edits, changes, path)

def edit_lockpick(path, text, changes):
    pattern = re.compile(r'LockpickDifficulty[(]"([^"]+)"[ ]*,[ ]*"[^"]+"[ ]*,[ ]*([0-9.]+)[ ]*,[ ]*([0-9.]+)[ ]*,[ ]*([0-9.]+)')
    edits = []
    pattern = re.compile(pattern.pattern.replace('[ ]*', '[ ' + chr(9) + ']*'))
    matches = list(pattern.finditer(mask(text)))
    if len(matches) != 4: raise ResourceError("Original lockpick difficulties changed")
    for match in matches:
        for group, value, field in [(2, number(float(match.group(2)) * 5), "pick_durability"), (3, "60.0", "movement_angle"), (4, "45.0", "success_angle")]:
            edits.append((match.start(group), match.end(group), value, field, match.group(1)))
    return apply(text, edits, changes, path)

def edit_difficulty(path, text, changes):
    visible, structure = mask(text), mask(text, strings=True)
    edits = []
    for match in re.finditer(r'Difficulty[(]"([^"]+)"[)]', visible):
        mode = match.group(1)
        if mode not in CAMPAIGN_MODES: continue
        opening = structure.find("{", match.end())
        end = block_end(structure, opening)
        local = visible[opening:end]
        values = list(re.finditer(r'HealthRegenFactor[(]([0-9.]+)[)]', local))
        if values:
            for value in values:
                edits.append((opening + value.start(1), opening + value.end(1), "1.0", "HealthRegenFactor", mode))
        else:
            edits.append((opening + 1, opening + 1, NL + "        HealthRegenFactor(1.0);", "HealthRegenFactor", mode))
    return apply(text, edits, changes, path)

def transform(path, data, changes):
    text = data.decode("utf-8-sig")
    if path in {"data/skills/default_levels.xml", "data/skills/common_skills.xml", "data/skills/stamina_skills.xml"}:
        result = edit_xml(path, text, changes)
    elif path.startswith("data/scripts/inventory/") and path.endswith(".scr"):
        result = edit_inventory(path, text, changes)
    elif path == "data/scripts/minigames/lockpickminigame.scr": result = edit_lockpick(path, text, changes)
    elif path == "data/scripts/difficultyparams.scr": result = edit_difficulty(path, text, changes)
    else: return data
    if result == text: return data
    out = result.encode("utf-8")
    if data.startswith(bytes([239,187,191])): out = bytes([239,187,191]) + out
    return out

def build(game, destination=None, *, resources_dir=None, report_dir=None, legacy_output=False):
    """Return a report in memory; write only explicitly selected output paths.

    legacy_output is an opt-in for historical callers. Release builds and tests
    must use explicit destinations, never the legacy source/report locations.
    """
    game = Path(game)
    archive = game / "DW/Data0.pak"
    raw = archive.read_bytes()
    if sha(raw) != BASE_SHA: raise ResourceError("Original Data0.pak identity changed; re-analysis required")
    changes, outputs, sources, diffs = [], {}, [], []
    with zipfile.ZipFile(archive) as source:
        selected = sorted([item for item in source.infolist() if item.filename.replace(chr(92), "/").lower() in {
            "data/skills/default_levels.xml", "data/skills/common_skills.xml", "data/skills/stamina_skills.xml", "data/scripts/minigames/lockpickminigame.scr", "data/scripts/difficultyparams.scr"
        } or (item.filename.replace(chr(92), "/").lower().startswith("data/scripts/inventory/") and item.filename.lower().endswith(".scr"))], key=lambda item: item.filename.lower())
        for info in selected:
            path = info.filename.replace(chr(92), "/").lower()
            original = source.read(info)
            result = transform(path, original, changes)
            if result == original: continue
            outputs[path] = result
            sources.append({"path": path, "archive": "DW/Data0.pak", "source_sha256": sha(original), "output_sha256": sha(result), "source_bytes": len(original), "output_bytes": len(result)})
            diffs += list(difflib.unified_diff(original.decode("utf-8-sig").splitlines(True), result.decode("utf-8-sig").splitlines(True), fromfile="original/" + path, tofile="custom/" + path))
    if not outputs or not any(c["field"] == "RopeMaxEnergy" for c in changes): raise ResourceError("Mandatory original rope property not processed")
    # This release includes the pinned Following resource; missing DLC is an
    # incomplete input, not permission to silently publish a smaller PAK.
    dlc = game / "DW_DLC17/DataDLC17_0.pak"
    if not dlc.is_file():
        raise ResourceError("Required official DLC17 archive missing")
    if dlc.is_file():
        dlc_sha = DLC_SHA
        if sha(dlc.read_bytes()) != dlc_sha: raise ResourceError("Official DLC17 archive identity changed")
        path = "data/scripts/inventory/inventory_special_dlc17.scr"
        with zipfile.ZipFile(dlc) as source:
            lookup = {item.filename.replace(chr(92), "/").lower(): item for item in source.infolist()}
            if path not in lookup: raise ResourceError("Official DLC17 inventory member missing")
            original = source.read(lookup[path])
        result = transform(path, original, changes)
        if result != original:
            outputs[path] = result
            sources.append({"path":path,"archive":"DW_DLC17/DataDLC17_0.pak","archive_sha256":dlc_sha,"source_sha256":sha(original),"output_sha256":sha(result),"source_bytes":len(original),"output_bytes":len(result)})
            diffs += list(difflib.unified_diff(original.decode("utf-8-sig").splitlines(True),result.decode("utf-8-sig").splitlines(True),fromfile="original-dlc17/"+path,tofile="custom/"+path))

    if legacy_output:
        resources_dir = resources_dir or ROOT / "src/resources"
        report_dir = report_dir or ROOT / "analysis/resources"
        destination = destination or ROOT / "dist/DyingLight_CustomGameplay/Data3.pak"
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as package:
        for path in sorted(outputs):
            info = zipfile.ZipInfo(path, date_time=(2026,11,27,0,0,0))
            info.compress_type = zipfile.ZIP_DEFLATED; info.create_system = 3; info.external_attr = 0o100644 << 16
            package.writestr(info, outputs[path], compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    pak_bytes = buffer.getvalue()
    with zipfile.ZipFile(io.BytesIO(pak_bytes)) as package:
        if package.testzip() is not None: raise ResourceError("Package CRC failed")
        if package.namelist() != sorted(outputs): raise ResourceError("Package entry mismatch")
        for path in outputs:
            if package.read(path) != outputs[path]: raise ResourceError("Packaged bytes changed")
    report = {"schema_version":1, "original_archive_sha256":BASE_SHA, "pak_sha256":sha(pak_bytes),
              "pak_entries":len(outputs), "changed_fields":len(changes), "sources":sources, "changes":changes,
              "source_policy":"Only original game resources used; Gameplay Enhanced content not merged",
              "protected":"AmmoCount, MaxStackCount, magazine, fire rate, weapon damage, materials, recipes, ordinary weapon StaminaUsage, quest state, force values and light night-only values remain unchanged",
              "grapple":"Default campaign cost normalized from 0.8 to1 with energy3; T8 gives exactly3x per-use regeneration at presetK1. Actual difficulty/preset modifiers require runtime binding review.",
              "runtime_needed":["exact auto-loot/through-wall/corpse filtering", "night ammo/rope/durability/lights", "stamina native cost/debit/availability guards", "instant craft native wait", "game UI/storage capacity integration"],
              "gameplay_tested":False}
    if destination is not None:
        destination = Path(destination)
        destination.parent.mkdir(parents=True, exist_ok=True)
        # Explicit legacy mode alone retains the historical overwrite behavior.
        with destination.open("wb" if legacy_output else "xb") as stream:
            stream.write(pak_bytes)
    if resources_dir is not None:
        for path, data in outputs.items():
            output = Path(resources_dir) / path
            output.parent.mkdir(parents=True, exist_ok=True)
            with output.open("wb" if legacy_output else "xb") as stream:
                stream.write(data)
    if report_dir is not None:
        analysis = Path(report_dir)
        analysis.mkdir(parents=True, exist_ok=True)
        for name, text in (("change_manifest.json", json.dumps(report, ensure_ascii=False, indent=2) + "\n"),
                           ("resources.diff", "".join(diffs))):
            with (analysis / name).open("w" if legacy_output else "x", encoding="utf-8") as stream:
                stream.write(text)
    return report

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", action="store_true")
    parser.add_argument("--game-dir", "--game", dest="game", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--resources-dir", type=Path)
    parser.add_argument("--report-dir", type=Path)
    parser.add_argument("--legacy-output", action="store_true", help="Explicitly regenerate historical src/resources and analysis/resources outputs")
    args = parser.parse_args()
    report = build(args.game, args.output, resources_dir=args.resources_dir, report_dir=args.report_dir, legacy_output=args.legacy_output)
    print(json.dumps({key:report[key] for key in ["pak_entries", "changed_fields", "pak_sha256", "gameplay_tested"]}, ensure_ascii=False))
