"""Hermetic regressions for the old src/resources + analysis/resources pollution."""
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import build_resources as resources
import dawnshift_config as config


class ResourceOutputTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="dawnshift-output-contract-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.game = self.root / "original"
        self.base = self.game / "DW/Data0.pak"
        self.dlc = self.game / "DW_DLC17/DataDLC17_0.pak"
        self.base.parent.mkdir(parents=True)
        self.dlc.parent.mkdir(parents=True)
        fields = {"ThrowHookRopeLength": "25", "RopeMaxEnergy": "1", "RopeEnergyRegenTime": "8",
                  "HealthRegenerationDelay": "5", "InventorySize": "4", "KickBaseDamageMul": "1", "EnemyGrabChance": "1"}
        xml = '<level id="1">' + ''.join(f'<prop n="{name}" v="{value}"/>' for name, value in fields.items()) + '</level>'
        with zipfile.ZipFile(self.base, "w") as archive:
            archive.writestr("data/skills/default_levels.xml", xml)
            archive.writestr("data/scripts/inventory/inventory.scr", 'Item("Bullet_Pistol", CategoryType_Ammo) { MaxAmmoCount(10); }')
        with zipfile.ZipFile(self.dlc, "w") as archive:
            archive.writestr("data/scripts/inventory/inventory_special_dlc17.scr", 'Item("Fuel_Can", CategoryType_InventoryItem) { MaxStackCount(5); }')
        self.sentinels = {}
        for name in ("src/resources/data/skills/default_levels.xml", "analysis/resources/change_manifest.json",
                     "analysis/resources/resources.diff", "dist/DyingLight_CustomGameplay/Data3.pak", "dist/DawnShift-0.2.2/DW/Data3.pak"):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(("historical sentinel " + name).encode())
            self.sentinels[path] = path.read_bytes()
        for patch in (mock.patch.object(resources, "ROOT", self.root), mock.patch.object(resources, "BASE_SHA", config.digest(self.base)),
                      mock.patch.object(resources, "DLC_SHA", config.digest(self.dlc))):
            patch.start()
            self.addCleanup(patch.stop)

    def snapshot(self):
        return {path.relative_to(self.root).as_posix(): (config.digest(path), path.stat().st_mtime_ns)
                for path in self.root.rglob("*") if path.is_file()}

    def unchanged(self):
        for path, value in self.sentinels.items():
            self.assertEqual(path.read_bytes(), value, str(path))

    def test_default_is_memory_only_even_with_historical_paths_present(self):
        before = self.snapshot()
        report = resources.build(self.game)
        self.assertEqual(report["pak_entries"], 2)
        self.assertEqual(self.snapshot(), before)

    def test_destination_only_cannot_touch_source_or_historical_reports(self):
        before = self.snapshot()
        destination = self.root / "temporary/Data3.pak"
        resources.build(self.game, destination)
        after = self.snapshot()
        after.pop("temporary/Data3.pak")
        self.assertEqual(after, before)
        self.unchanged()

    def test_explicit_resource_and_report_directories_are_isolated(self):
        destination = self.root / "temporary/Data3.pak"
        report = resources.build(self.game, destination, resources_dir=self.root / "temporary/resources", report_dir=self.root / "temporary/report")
        self.assertEqual(report["pak_sha256"], config.digest(destination))
        self.assertTrue((self.root / "temporary/report/change_manifest.json").is_file())
        self.assertTrue((self.root / "temporary/resources/data/skills/default_levels.xml").is_file())
        self.unchanged()

    def test_existing_explicit_pak_is_not_overwritten(self):
        destination = self.root / "existing.pak"
        destination.write_bytes(b"old output")
        with self.assertRaises(FileExistsError):
            resources.build(self.game, destination)
        self.assertEqual(destination.read_bytes(), b"old output")
        self.unchanged()

    def test_missing_dlc_and_changed_original_fail_before_output(self):
        before = self.snapshot()
        with mock.patch.object(resources, "BASE_SHA", "0" * 64):
            with self.assertRaisesRegex(resources.ResourceError, "identity changed"):
                resources.build(self.game, self.root / "out.pak")
        self.assertEqual(self.snapshot(), before)
        self.dlc.unlink()
        with self.assertRaisesRegex(resources.ResourceError, "DLC17.*missing"):
            resources.build(self.game, self.root / "out.pak")
        self.assertFalse((self.root / "out.pak").exists())
        self.unchanged()

    def test_legacy_output_requires_explicit_opt_in(self):
        resources.build(self.game, legacy_output=True)
        self.assertNotEqual((self.root / "analysis/resources/change_manifest.json").read_bytes(), self.sentinels[self.root / "analysis/resources/change_manifest.json"])
        self.assertTrue(zipfile.is_zipfile(self.root / "dist/DyingLight_CustomGameplay/Data3.pak"))
        self.assertEqual((self.root / "dist/DawnShift-0.2.2/DW/Data3.pak").read_bytes(), self.sentinels[self.root / "dist/DawnShift-0.2.2/DW/Data3.pak"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
