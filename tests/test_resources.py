"""固定资源构建的原始字节、最小修改与失败行为断言；不启动游戏。"""
from pathlib import Path
import importlib.util
import json
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile
import re
import os
import argparse
import sys
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("resources", ROOT / "tools/build_resources.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
GAME = Path(os.environ["DAWNSHIFT_GAME_DIR"]) if os.environ.get("DAWNSHIFT_GAME_DIR") else None
PAK = Path(os.environ["DAWNSHIFT_PAK"]) if os.environ.get("DAWNSHIFT_PAK") else None

class ResourceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="dawnshift-resources-")
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.fixture = Path(cls.temporary.name)
        cls.pak = cls.fixture / "Data3.pak"
        cls.manifest = None

    def require_original(self):
        if GAME is None:
            self.skipTest("Pass --game-dir or DAWNSHIFT_GAME_DIR for original-resource tests")
        if self.__class__.manifest is None:
            self.__class__.manifest = module.build(GAME, self.pak)
            if PAK is not None:
                self.assertEqual(Path(PAK).read_bytes(), self.pak.read_bytes(), "Build PAK differs from a fresh original-resource transformation")

    def test_original_identity_and_reproducibility(self):
        self.require_original()
        with tempfile.TemporaryDirectory() as temporary:
            first, second = Path(temporary) / "first.pak", Path(temporary) / "second.pak"
            a = module.build(GAME, destination=first)
            b = module.build(GAME, destination=second)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            self.assertEqual(a["pak_sha256"], b["pak_sha256"])
            self.assertFalse(a["gameplay_tested"])

    def test_instant_food_and_quest_halva(self):
        self.require_original()
        with zipfile.ZipFile(GAME / "DW/Data0.pak") as original:
            base = "data/scripts/inventory/"
            ids = module.mask(original.read(base + "validitemids.scr").decode("utf-8-sig"))
            inventory = original.read(base + "inventory.scr").decode("utf-8-sig")
            events = original.read(base + "inventory_gaas_2.scr").decode("utf-8-sig")
        names = {int(number): name for number, name in re.findall(r'Item\((\d+),\s*"(Cons_\w+)"\);', ids)}
        expected = ["Cons_" + suffix for suffix in ("Baklava", "Burger", "Cookies", "DriedFruits", "EnergyBar",
                                                    "Halva", "Nuts", "Pita", "Sweets")]
        self.assertEqual([names[number] for number in range(260, 269)], expected)
        instant = []
        for name, category, start, end in module.item_blocks(inventory):
            block = module.mask(inventory[start:end])
            if "UseOnPickUp(true);" in block:
                self.assertEqual(category, "CategoryType_Medkit", name)
                self.assertIn("ItemType(ItemType_Medkit);", block, name)
                instant.append(name)
        self.assertCountEqual(instant, expected)
        self.assertEqual(names[3081], "Cons_Halva_Event")
        event = [module.mask(events[start:end]) for name, _, start, end in module.item_blocks(events) if name == names[3081]]
        self.assertEqual(len(event), 1)
        self.assertIn("ItemType(ItemType_QuestItem);", event[0])
        self.assertNotIn("UseOnPickUp(true);", event[0])

    def test_protected_inventory_calls(self):
        self.require_original()
        source = GAME / "DW/Data0.pak"
        pak = self.pak
        protected = re.compile(r'(?<![A-Za-z0-9_])(?:AmmoCount|MaxStackCount|Damage|Shoot\w*|Reload\w*|Condition|StaminaUsage|RepairPart|Price)[(][^' + chr(10) + r']*')
        with zipfile.ZipFile(source) as original, zipfile.ZipFile(pak) as output:
            lookup = {info.filename.replace(chr(92), "/").lower(): info for info in original.infolist()}
            for path in output.namelist():
                if "/inventory/" not in path: continue
                if path in lookup:
                    before = original.read(lookup[path]).decode("utf-8-sig")
                else:
                    with zipfile.ZipFile(GAME / "DW_DLC17/DataDLC17_0.pak") as dlc:
                        members = {item.filename.replace(chr(92), "/").lower():item for item in dlc.infolist()}
                        before = dlc.read(members[path]).decode("utf-8-sig")
                after = output.read(path).decode("utf-8-sig")
                self.assertEqual(protected.findall(before), protected.findall(after), path)

    def test_five_times_every_explicit_ammo_cap(self):
        self.require_original()
        manifest = self.manifest
        caps = [row for row in manifest["changes"] if row["field"] == "MaxAmmoCount"]
        self.assertEqual(len(caps), 34)
        for row in caps: self.assertEqual(int(row["after"]), int(row["before"]) * 5)
        self.assertEqual([row for row in manifest["changes"] if row["field"] == "MaxStackCount"], [])
        names = {row["context"] for row in caps}
        self.assertIn("Bullet_Pistol", names)
        self.assertIn("Bullet_Rifle", names)
        self.assertIn("Bullet_Shotgun", names)
        self.assertTrue(any("Bolt" in name or "Impact" in name for name in names))

    def test_xml_multiroots_and_fixed_values(self):
        self.require_original()
        with zipfile.ZipFile(self.pak) as pak:
            text = pak.read("data/skills/default_levels.xml").decode("utf-8-sig")
        root = ET.fromstring("<resource>" + text + "</resource>")
        props = {item.attrib["n"]:item.attrib["v"] for item in root.iter("prop")}
        self.assertEqual(float(props["RopeMaxEnergy"]), 3)
        self.assertEqual(float(props["ThrowHookRopeLength"]), 75)
        self.assertEqual(float(props["HealthRegenerationDelay"]), -1)
        self.assertEqual(float(props["HealthRegenerationMaxLevel"]), -1)
        self.assertEqual(float(props["HealthRegenerationTimeToMax"]), 5)
        self.assertEqual(float(props["EnemyGrabChance"]), 0.5)
        self.assertEqual(float(props["HealthPerSecond"]), 0)
        self.assertEqual(float(props["KickBaseForceMul"]), 1)
        self.assertEqual(float(props["KickBaseDamageMul"]), 5)
        self.assertEqual(float(props["AirKickBaseDamageMul"]), 5)
        self.assertEqual(float(props["WrestlingKickBaseDamageMul"]), 25)
        self.assertEqual(float(props["FallingHeightToRespawn"]), 150)
        self.assertEqual(float(props["MaxStamina"]), 1)
        self.assertEqual(float(props["InventorySize"]), 12)
        self.assertEqual(float(props["MaxAmmoPistol"]), 250)
        self.assertEqual(float(props["MaxAmmoRifle"]), 600)
        self.assertEqual(float(props["MaxAmmoShotgun"]), 100)
        self.assertNotIn("EquipmentSlotsCount", props)
        self.assertEqual(float(props["QuickSlotsCount"]), 4)
        with zipfile.ZipFile(self.pak) as pak:
            common_text = pak.read("data/skills/common_skills.xml").decode("utf-8-sig")
        common_root = ET.fromstring("<resource>" + common_text + "</resource>")
        skill_inventory = [float(e.attrib["change"]) for e in common_root.iter("effect") if e.get("id") == "InventorySize"]
        self.assertEqual(skill_inventory, [12.0, 18.0])

    def test_all_kick_damage_declarations_and_source_match(self):
        self.require_original()
        path = "data/skills/default_levels.xml"
        with zipfile.ZipFile(GAME / "DW/Data0.pak") as original, zipfile.ZipFile(self.pak) as package:
            member = next(item for item in original.infolist() if item.filename.replace(chr(92), "/").lower() == path)
            before = ET.fromstring("<resource>" + original.read(member).decode("utf-8-sig") + "</resource>")
            generated = package.read(path)
        after = ET.fromstring("<resource>" + generated.decode("utf-8-sig") + "</resource>")
        # Retain declaration order: a dict of the last values hides the initial
        # AirKick=1.5 declaration and cannot detect a missed level-1 override.
        expected = {
            "KickBaseDamageMul": ([1.0, 1.0], [5.0, 5.0]),
            "AirKickBaseDamageMul": ([1.5, 1.0], [7.5, 5.0]),
            "WrestlingKickBaseDamageMul": ([5.0], [25.0]),
        }
        for name, (original_values, output_values) in expected.items():
            with self.subTest(property=name):
                self.assertEqual([float(p.attrib["v"]) for p in before.iter("prop") if p.attrib["n"] == name], original_values)
                self.assertEqual([float(p.attrib["v"]) for p in after.iter("prop") if p.attrib["n"] == name], output_values)
        reference = ROOT / "src/resources" / path
        if reference.is_file():
            self.assertEqual(reference.read_bytes(), generated)
        scope = json.loads((ROOT / "src/policy/release_scope.json").read_text(encoding="utf-8"))
        adjustment = next(item for item in scope["scope_adjustments"] if item["requirement"] == "NIGHT-KICK-KNOCKBACK")
        self.assertEqual(adjustment["kick_damage_multiplier"], 5)

    def test_kick_force_motion_and_skill_effects_preserved(self):
        self.require_original()
        protected = {"KickBaseForceMul", "AirKickPhysicsDamage", "WrestlingKickPhysicsDamage",
                     "AirKickRangeMul", "WrestlingKickRangeMul", "WrestlingKickCooldown", "WrestlingKickFastStandUp"}
        damage_effects = {"KickBaseDamageMul", "AirKickBaseDamageMul", "WrestlingKickBaseDamageMul", "KickDamageMul"}
        with zipfile.ZipFile(GAME / "DW/Data0.pak") as original, zipfile.ZipFile(self.pak) as package:
            lookup = {item.filename.replace(chr(92), "/").lower(): item for item in original.infolist()}
            for path in ("data/skills/default_levels.xml", "data/skills/common_skills.xml",
                         "data/skills/stamina_skills.xml"):
                original_bytes = original.read(lookup[path])
                output_bytes = package.read(path) if path in package.namelist() else original_bytes
                before = ET.fromstring("<resource>" + original_bytes.decode("utf-8-sig") + "</resource>")
                after = ET.fromstring("<resource>" + output_bytes.decode("utf-8-sig") + "</resource>")
                with self.subTest(path=path):
                    self.assertEqual([e.attrib for e in before.iter("effect") if e.get("id") in damage_effects],
                                     [e.attrib for e in after.iter("effect") if e.get("id") in damage_effects])
                    if path.endswith("default_levels.xml"):
                        for name in protected:
                            original_values = [p.attrib for p in before.iter("prop") if p.get("n") == name]
                            self.assertTrue(original_values, name)
                            self.assertEqual(original_values, [p.attrib for p in after.iter("prop") if p.get("n") == name], name)
            # The original legend file has nonstandard XML banner comments.
            # No override means its additive kick effects keep original bytes.
            self.assertNotIn("data/skills/legend_skills.xml", package.namelist())
            self.assertNotIn("data/skills/tutorial_levels.xml", package.namelist())
            self.assertNotIn("data/skills/default_levels_kiosk.xml", package.namelist())

    def test_no_quest_or_other_unrequested_edits(self):
        before = 'Item("story", CategoryType_InventoryItem) { ItemType(ItemType_QuestItem); MaxStackCount(9); }'
        changes = []
        self.assertEqual(module.edit_inventory("data/scripts/inventory/test.scr", before, changes), before)
        self.assertEqual(changes, [])
        source = 'Item("gun", CategoryType_Firearm) { AmmoCount(10); MaxStackCount(2); StaminaUsage(0.8); }'
        result = module.edit_inventory("data/scripts/inventory/test.scr", source, [])
        self.assertEqual(result, source)
        throwable = 'Item("knife", CategoryType_Throwable) { MaxStackCount(99); }'
        self.assertEqual(module.edit_inventory("data/scripts/inventory/test.scr", throwable, []), throwable)

    def test_comments_and_nested_strings_unchanged(self):
        source = '// Item("noise", CategoryType_Ammo) { MaxAmmoCount(10); }' + chr(10) + 'Item("valid", CategoryType_Ammo) { MaxAmmoCount(10); Mesh("{{{.msh"); }'
        changes = []
        output = module.edit_inventory("data/scripts/inventory/test.scr", source, changes)
        self.assertIn('MaxAmmoCount(10); }' + chr(10), output)
        self.assertIn('MaxAmmoCount(50)', output)
        self.assertEqual(len(changes), 1)

    def test_capacity_tabs_nested_calls_and_integer_limits(self):
        text = 'Item("basic", CategoryType_Ammo) { MaxAmmoCount(10)' + chr(9) + '; Crafting() { MaxStackCount(7); } }'
        changed = module.edit_inventory("data/scripts/inventory/test.scr", text, [])
        self.assertIn('MaxAmmoCount(50)' + chr(9) + ';', changed)
        self.assertIn('Crafting() { MaxStackCount(7); }', changed)
        with self.assertRaises(module.ResourceError):
            module.edit_inventory("data/scripts/inventory/test.scr", 'Item("large", CategoryType_Ammo) { MaxAmmoCount(600000000); }', [])

    def test_required_original_fields_missing(self):
        with self.assertRaises(module.ResourceError):
            module.edit_xml("data/skills/default_levels.xml", '<level id="1"><prop n="MaxHealth" v="100"/></level>', [])
        with self.assertRaises(module.ResourceError):
            module.edit_lockpick("lockpick", 'sub main() {}', [])
        with self.assertRaises(module.ResourceError):
            module.mask('Item("bad', strings=True)

    def test_skill_increment_corrections_and_melee_preservation(self):
        source = '<skill id="a"><effect id="HealthRegenerationMaxLevel" change="10"/><effect id="RopeMaxEnergy" change="1.5"/><effect id="InventorySize" change="4"/><effect id="InfiniteStamina" change="1"/></skill>'
        result = module.edit_xml("data/skills/common_skills.xml", source, [])
        root = ET.fromstring(result)
        props = {item.attrib["id"]:item.attrib["change"] for item in root}
        self.assertEqual(props["HealthRegenerationMaxLevel"], "0")
        self.assertEqual(props["RopeMaxEnergy"], "0")
        self.assertEqual(props["InventorySize"], "12")
        self.assertEqual(props["InfiniteStamina"], "1")

    def test_xml_comments_and_tabbed_properties(self):
        self.require_original()
        with zipfile.ZipFile(GAME / "DW/Data0.pak") as archive:
            member = next(item for item in archive.infolist() if item.filename.replace(chr(92), "/").lower() == "data/skills/default_levels.xml")
            source = archive.read(member).decode("utf-8-sig")
        source = source.replace('<level id="1">', '<level id="1"><!-- <prop n="SearchDurationMul" v="9"/> -->', 1)
        source = source.replace('<prop n="KickBaseDamageMul" v="1"/>', '<prop' + chr(9) + 'n="KickBaseDamageMul"' + chr(9) + 'v="1"/>')
        output = module.edit_xml("data/skills/default_levels.xml", source, [])
        root = ET.fromstring("<resource>" + output + "</resource>")
        self.assertAlmostEqual(float(next(p.attrib["v"] for p in root.iter("prop") if p.attrib["n"] == "SearchDurationMul")), 1 / 3)
        self.assertTrue(all(float(p.attrib["v"]) == 5 for p in root.iter("prop") if p.attrib["n"] == "KickBaseDamageMul"))
        self.assertIn('<!-- <prop n="SearchDurationMul" v="9"/> -->', output)

    def test_campaign_difficulty_health_only(self):
        source = 'Difficulty("Hard") { HealthRegenFactor(3.0); Damage(8); }' + chr(10) + 'Difficulty("Special") { HealthRegenFactor(4.0); }'
        result = module.edit_difficulty("difficulty", source, [])
        self.assertIn('Difficulty("Hard") { HealthRegenFactor(1.0); Damage(8); }', result)
        self.assertIn('Difficulty("Special") { HealthRegenFactor(4.0); }', result)

    def test_untouched_stack_only_inventory_files_omitted_from_pak(self):
        self.require_original()
        with zipfile.ZipFile(self.pak) as package:
            names = set(package.namelist())
        for omitted in (
            "data/scripts/inventory/inventory.scr",
            "data/scripts/inventory/inventory_buggy.scr",
            "data/scripts/inventory/inventory_gen_dlc49.scr",
            "data/scripts/inventory/inventory_legendary.scr",
            "data/scripts/inventory/inventory_special_dlc17.scr",
            "data/scripts/inventory/inventory_special_dlc49.scr",
        ):
            self.assertNotIn(omitted, names)
        self.assertEqual(len(names), 16)

    def test_package_entry_paths_and_crc(self):
        self.require_original()
        with zipfile.ZipFile(self.pak) as package:
            self.assertIsNone(package.testzip())
            names = package.namelist()
            self.assertEqual(names, sorted(names))
            self.assertTrue(all(name.startswith("data/") and ".." not in name.split("/") for name in names))
            self.assertFalse(any("night" in name and name.endswith(".dll") for name in names))
            self.assertNotIn("data/default_player_setup.scr", names)

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--game-dir", type=Path, required=GAME is None)
    parser.add_argument("--pak", type=Path, default=PAK)
    args, remaining = parser.parse_known_args()
    GAME = args.game_dir or GAME
    PAK = args.pak
    unittest.main(argv=[sys.argv[0]] + remaining, verbosity=2)
