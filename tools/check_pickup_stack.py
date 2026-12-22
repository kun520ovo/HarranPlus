"""Inspect shipped ASI/PDB and exercise its actual callbacks on small private threads."""
from pathlib import Path
import argparse
import ctypes as ct
from ctypes import wintypes as wt
import json
import subprocess
import sys
import unittest

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import pe_inspect
import x64_decode


class Symbol(ct.Structure):
    _fields_ = [
        ("SizeOfStruct", wt.ULONG), ("TypeIndex", wt.ULONG), ("Reserved", ct.c_uint64 * 2),
        ("Index", wt.ULONG), ("Size", wt.ULONG), ("ModBase", ct.c_uint64), ("Flags", wt.ULONG),
        ("Value", ct.c_uint64), ("Address", ct.c_uint64), ("Register", wt.ULONG),
        ("Scope", wt.ULONG), ("Tag", wt.ULONG), ("NameLen", wt.ULONG), ("MaxNameLen", wt.ULONG),
        ("Name", ct.c_char * 1),
    ]


class SourceLine(ct.Structure):
    _fields_ = [
        ("SizeOfStruct", wt.DWORD), ("Key", ct.c_void_p), ("LineNumber", wt.DWORD),
        ("FileName", ct.c_char_p), ("Address", ct.c_uint64),
    ]


EXPECTED_SOURCE_SUFFIXES = {
    "DllMain": ("/dll_entry.cpp",),
    "isGameProcess": ("/dll_entry.cpp",),
    "hookAddCore": ("/pickup_hooks.cpp", "/pickup/context.inl"),
    "updatePickup": ("/pickup_hooks.cpp", "/pickup/context.inl"),
    "autoLoot": ("/pickup_hooks.cpp", "/pickup/scanner.inl"),
}


def _is_runtime_symbol(label: str) -> bool:
    return (
        label.startswith("dying_light::")
        or label.startswith("DyingLight")
        or label.startswith("CustomGameplay")
        or label in ("DllMain", "InitializeASI")
        or label.startswith("`anonymous namespace'::")
    )


def inspect(asi, symbols_asi=None):
    asi = Path(asi).resolve()
    sym_asi = Path(symbols_asi).resolve() if symbols_asi else asi
    pe = pe_inspect.PEImage.from_file(asi)
    pdata = {f.begin_address: f for f in pe.exception_functions()}
    sym_pe = pe if sym_asi == asi else pe_inspect.PEImage.from_file(sym_asi)
    sym_pdata = pdata if sym_asi == asi else {f.begin_address: f for f in sym_pe.exception_functions()}
    shipped_by_size = {}
    if sym_asi != asi:
        for func in pdata.values():
            size = func.end_address - func.begin_address
            shipped_by_size.setdefault(size, []).append(func)

    def map_to_shipped(sym_rva):
        if sym_asi == asi:
            return sym_rva
        sym_func = sym_pdata[sym_rva]
        size = sym_func.end_address - sym_func.begin_address
        sym_sig = x64_decode.normalized_signature(
            x64_decode.disasm(sym_pe.get_data(sym_rva, min(size, 512)), sym_rva)
        )
        matches = []
        for cand in shipped_by_size.get(size, ()):
            cand_sig = x64_decode.normalized_signature(
                x64_decode.disasm(pe.get_data(cand.begin_address, min(size, 512)), cand.begin_address)
            )
            if cand_sig == sym_sig:
                matches.append(cand.begin_address)
        assert len(matches) == 1, (hex(sym_rva), size, [hex(m) for m in matches])
        return matches[0]

    dbg = ct.WinDLL("dbghelp")
    kernel = ct.WinDLL("kernel32")
    kernel.GetCurrentProcess.restype = wt.HANDLE
    process = kernel.GetCurrentProcess()
    dbg.SymSetOptions.argtypes = [wt.DWORD]
    dbg.SymSetOptions(0x10 | 0x2 | 0x80000)
    dbg.SymInitializeW.argtypes = [wt.HANDLE, wt.LPCWSTR, wt.BOOL]
    assert dbg.SymInitializeW(process, str(sym_asi.parent), False)
    dbg.SymLoadModuleExW.argtypes = [
        wt.HANDLE, wt.HANDLE, wt.LPCWSTR, wt.LPCWSTR, ct.c_uint64, wt.DWORD, ct.c_void_p, wt.DWORD,
    ]
    dbg.SymLoadModuleExW.restype = ct.c_uint64
    base = dbg.SymLoadModuleExW(process, None, str(sym_asi), None, 0x180000000, 0, None, 0)
    assert base
    callback = ct.WINFUNCTYPE(wt.BOOL, ct.POINTER(Symbol), wt.ULONG, ct.c_void_p)
    dbg.SymEnumSymbols.argtypes = [wt.HANDLE, ct.c_uint64, ct.c_char_p, callback, ct.c_void_p]
    dbg.SymEnumSymbols.restype = wt.BOOL
    dbg.SymGetLineFromAddr64.argtypes = [wt.HANDLE, ct.c_uint64, ct.POINTER(wt.DWORD), ct.POINTER(SourceLine)]
    dbg.SymGetLineFromAddr64.restype = wt.BOOL

    def expected_source(rva, name):
        line = SourceLine()
        line.SizeOfStruct = ct.sizeof(line)
        displacement = wt.DWORD()
        if not dbg.SymGetLineFromAddr64(process, base + rva, ct.byref(displacement), ct.byref(line)):
            return False
        filename = line.FileName.decode("utf-8", "replace").replace("\\", "/")
        return any(filename.endswith(suffix) for suffix in EXPECTED_SOURCE_SUFFIXES[name])

    result = {}
    all_runtime_frames = []
    try:
        for name in EXPECTED_SOURCE_SUFFIXES:
            symbols = []

            @callback
            def collect(pointer, size, context):
                s = pointer.contents
                label = ct.string_at(ct.addressof(s) + Symbol.Name.offset, s.NameLen).decode("utf-8", "replace")
                symbols.append((s.Address - base, label))
                return True

            assert dbg.SymEnumSymbols(process, base, ("*" + name + "*").encode(), collect, None)
            candidates = [(rva, label) for rva, label in symbols if label == name or label.endswith("::" + name)]
            candidates = [x for x in candidates if expected_source(x[0], name)]
            assert len(candidates) == 1, (name, candidates)
            sym_rva, label = candidates[0]
            rva = map_to_shipped(sym_rva)
            func = pdata[rva]
            instructions = x64_decode.disasm(pe.get_data(rva, min(func.end_address - rva, 512)), rva)
            frame = x64_decode.stack_allocation_bytes(instructions, limit=30)
            row = {
                "rva": hex(rva),
                "name": label,
                "stack_allocation_bytes": frame,
                "prologue": [i.format_short() for i in instructions[:14]],
            }
            if name in ("hookAddCore",):
                slots = []
                for slot in x64_decode.find_rip_load_then_test_slots(instructions):
                    section = pe.section_by_rva(slot)
                    if section and (section.characteristics & pe_inspect.IMAGE_SCN_MEM_WRITE):
                        zero_fill = slot - section.virtual_address >= section.raw_size
                        if zero_fill or pe.get_data(slot, 8) == bytes(8):
                            slots.append(slot)
                assert len(slots) == 1, (name, slots)
                row["original_slot_rva"] = hex(slots[0])
            result[name] = row

        # Audit every compiled function in the shipped ASI's .pdata against a strict 4 KB stack ceiling.
        if sym_asi == asi:
            all_funcs = {}

            @callback
            def collect_all(pointer, size, context):
                s = pointer.contents
                if s.Tag == 5:
                    label = ct.string_at(ct.addressof(s) + Symbol.Name.offset, s.NameLen).decode("utf-8", "replace")
                    if _is_runtime_symbol(label):
                        all_funcs[s.Address - base] = label
                return True

            assert dbg.SymEnumSymbols(process, base, b"*", collect_all, None)
            for rva, label in sorted(all_funcs.items()):
                func = pdata.get(rva)
                if func is None:
                    continue
                instructions = x64_decode.disasm(pe.get_data(rva, min(func.end_address - rva, 128)), rva)
                frame = x64_decode.stack_allocation_bytes(instructions, limit=30)
                all_runtime_frames.append({"rva": hex(rva), "name": label, "stack_allocation_bytes": frame})
        else:
            for rva, func in sorted(pdata.items()):
                instructions = x64_decode.disasm(pe.get_data(rva, min(func.end_address - rva, 128)), rva)
                frame = x64_decode.stack_allocation_bytes(instructions, limit=30)
                all_runtime_frames.append({"rva": hex(rva), "name": hex(rva), "stack_allocation_bytes": frame})
    finally:
        dbg.SymCleanup.argtypes = [wt.HANDLE]
        dbg.SymCleanup(process)
    return result, all_runtime_frames


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--asi", type=Path, required=True)
    parser.add_argument("--symbols-asi", type=Path)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    details, all_frames = inspect(args.asi, args.symbols_asi)
    max_frame = max(all_frames, key=lambda r: r["stack_allocation_bytes"])
    runs = []

    class Tests(unittest.TestCase):
        def test_compiled_frame_budget(self):
            for name, row in details.items():
                with self.subTest(function=name):
                    self.assertLessEqual(row["stack_allocation_bytes"], 4096)

        def test_all_runtime_frame_budgets(self):
            self.assertGreaterEqual(len(all_frames), 100)
            for row in all_frames:
                if row["stack_allocation_bytes"] > 4096:
                    self.fail(f"Runtime stack frame exceeds 4096 bytes: {row}")

        def test_real_artifact_small_stack_passthrough(self):
            for name, kind in (("hookAddCore", "addcore"),):
                row = details[name]
                for stack in (65536, 131072):
                    with self.subTest(function=name, stack=stack):
                        command = [str(args.host.resolve()), str(args.asi.resolve()), row["rva"], row["original_slot_rva"], str(stack), kind]
                        p = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20, creationflags=subprocess.CREATE_NO_WINDOW)
                        text = p.stdout.decode("utf-8", "replace")
                        runs.append({"name": name, "stack": stack, "return_code": p.returncode, "output": text, "command": command})
                        self.assertEqual(p.returncode, 0, text)
                        self.assertIn("PASS shipped ASI callback", text)

    result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(Tests))
    args.report.write_text(
        json.dumps({
            "status": "passed" if result.wasSuccessful() else "failed",
            "asi": str(args.asi),
            "functions": details,
            "all_runtime_function_count": len(all_frames),
            "all_runtime_max_stack": max_frame,
            "runs": runs,
            "game_loaded": False,
        }, indent=2) + "\n",
        encoding="utf-8",
    )
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
