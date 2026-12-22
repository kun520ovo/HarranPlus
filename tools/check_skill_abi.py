"""Exercise the actual ASI's skill wrapper against pinned native leaf code in private memory."""
from pathlib import Path
import argparse
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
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


def _map_function(sym_pe, sym_pdata, shipped_pe, shipped_by_size, sym_rva):
    sym_func = sym_pdata[sym_rva]
    size = sym_func.end_address - sym_func.begin_address
    sym_insns = x64_decode.disasm(sym_pe.get_data(sym_rva, size), sym_rva)
    sym_sig = x64_decode.normalized_signature(sym_insns)
    matches = []
    for cand in shipped_by_size.get(size, ()):
        cand_insns = x64_decode.disasm(shipped_pe.get_data(cand.begin_address, size), cand.begin_address)
        if x64_decode.normalized_signature(cand_insns) == sym_sig:
            matches.append((cand.begin_address, cand_insns))
    assert len(matches) == 1, (hex(sym_rva), size, [hex(m[0]) for m in matches])
    return matches[0][0], sym_insns, matches[0][1]


def symbols(asi, symbols_asi=None):
    asi = Path(asi).resolve()
    sym_asi = Path(symbols_asi).resolve() if symbols_asi else asi
    dbg = ct.WinDLL("dbghelp")
    kernel = ct.WinDLL("kernel32")
    kernel.GetCurrentProcess.restype = wt.HANDLE
    process = kernel.GetCurrentProcess()
    dbg.SymSetOptions.argtypes = [wt.DWORD]
    dbg.SymSetOptions(0x10 | 0x2 | 0x400 | 0x80000)
    dbg.SymInitializeW.argtypes = [wt.HANDLE, wt.LPCWSTR, wt.BOOL]
    assert dbg.SymInitializeW(process, str(sym_asi.parent), False)
    dbg.SymLoadModuleExW.argtypes = [
        wt.HANDLE, wt.HANDLE, wt.LPCWSTR, wt.LPCWSTR, ct.c_uint64, wt.DWORD, ct.c_void_p, wt.DWORD,
    ]
    dbg.SymLoadModuleExW.restype = ct.c_uint64
    callback = ct.WINFUNCTYPE(wt.BOOL, ct.POINTER(Symbol), wt.ULONG, ct.c_void_p)
    dbg.SymEnumSymbols.argtypes = [wt.HANDLE, ct.c_uint64, ct.c_char_p, callback, ct.c_void_p]
    rows = []
    try:
        base = dbg.SymLoadModuleExW(process, None, str(sym_asi), None, 0x180000000, 0, None, 0)
        assert base

        @callback
        def collect(pointer, size, context):
            s = pointer.contents
            name = ct.string_at(ct.addressof(s) + Symbol.Name.offset, s.NameLen).decode("utf-8", "replace")
            rows.append({"rva": s.Address - base, "size": s.Size, "tag": s.Tag, "name": name})
            return True

        for pattern in (b"*hookSkillFloat*", b"*g_original*", b"*DyingLightSkillFloatDispatch*"):
            assert dbg.SymEnumSymbols(process, base, pattern, collect, None)
        hooks = [r for r in rows if r["name"] == "hookSkillFloat" or r["name"].endswith("::hookSkillFloat")]
        dispatch = [r for r in rows if r["name"] == "DyingLightSkillFloatDispatch" and r["size"] > 0]
        assert len(dispatch) == 1, dispatch
        sym_pe = pe_inspect.PEImage.from_file(sym_asi)
        code = sym_pe.get_data(dispatch[0]["rva"], dispatch[0]["size"])
        refs = x64_decode.rip_targets(x64_decode.disasm(code, dispatch[0]["rva"]))
        slots = [r for r in rows if r["name"].endswith("::g_original") and r["size"] >= 8 and r["tag"] == 7 and r["rva"] in refs]
        assert len(hooks) == len(slots) == 1, (hooks, slots)
        if sym_asi == asi:
            return {"hook": hooks[0], "original_array": slots[0]}
        shipped_pe = pe_inspect.PEImage.from_file(asi)
        sym_pdata = {f.begin_address: f for f in sym_pe.exception_functions()}
        shipped_by_size = {}
        for func in shipped_pe.exception_functions():
            shipped_by_size.setdefault(func.end_address - func.begin_address, []).append(func)
        shipped_hook_rva, _, _ = _map_function(sym_pe, sym_pdata, shipped_pe, shipped_by_size, hooks[0]["rva"])
        _, sym_disp_insns, shipped_disp_insns = _map_function(
            sym_pe, sym_pdata, shipped_pe, shipped_by_size, dispatch[0]["rva"]
        )
        mapped_slots = {
            shipped_i.rip_target
            for sym_i, shipped_i in zip(sym_disp_insns, shipped_disp_insns)
            if sym_i.rip_target == slots[0]["rva"] and shipped_i.rip_target is not None
        }
        assert len(mapped_slots) == 1, mapped_slots
        shipped_slot_rva = next(iter(mapped_slots))
        return {
            "hook": {**hooks[0], "rva": shipped_hook_rva},
            "original_array": {**slots[0], "rva": shipped_slot_rva},
        }
    finally:
        dbg.SymCleanup.argtypes = [wt.HANDLE]
        dbg.SymCleanup(process)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--asi", type=Path, required=True)
    parser.add_argument("--symbols-asi", type=Path)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--expect-broken", action="store_true")
    args = parser.parse_args()
    raw = args.game.read_bytes()
    assert hashlib.sha256(raw).hexdigest() == "59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa"
    pe = pe_inspect.PEImage(raw)
    getter = pe.get_data(0xC58E40, 0xE1)
    assert getter.startswith(bytes.fromhex("48 8b 01 4c 63 c2 4e 8b 0c c0"))
    fixture = args.report.with_suffix(".getter.bin")
    fixture.write_bytes(getter)
    sym_asi = args.symbols_asi or args.asi
    binding = symbols(args.asi, sym_asi)
    runs = []

    class Tests(unittest.TestCase):
        def execute(self, case, expected):
            command = [
                str(args.host.resolve()), str(args.asi.resolve()),
                hex(binding["hook"]["rva"]), hex(binding["original_array"]["rva"]),
                str(fixture.resolve()), case,
            ]
            p = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20, creationflags=subprocess.CREATE_NO_WINDOW)
            output = p.stdout.decode("utf-8", "replace")
            runs.append({"case": case, "exit_code": p.returncode, "output": output, "command": command})
            self.assertEqual(p.returncode, expected, output)
            if expected == 0:
                self.assertIn("PASS shipped ASI", output)

        def test_register_post_state(self):
            self.execute("registers", 10 if args.expect_broken else 0)

        def test_save_style_store(self):
            self.execute("save-store", 0xC0000005 if args.expect_broken else 0)

    result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(Tests))
    report = {
        "status": "passed" if result.wasSuccessful() else "failed",
        "expected_broken": args.expect_broken,
        "asi": str(args.asi),
        "asi_sha256": hashlib.sha256(args.asi.read_bytes()).hexdigest(),
        "pdb_sha256": hashlib.sha256(sym_asi.with_suffix(".pdb").read_bytes()).hexdigest(),
        "binding": binding,
        "getter_sha256": hashlib.sha256(getter).hexdigest(),
        "runs": runs,
        "scope": "actual ASI in non-game private host; copied original leaf getter uses private data; original game application not run",
    }
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
