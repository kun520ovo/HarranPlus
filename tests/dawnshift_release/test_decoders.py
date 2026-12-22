"""Unit tests for the zero-dependency PE32+ parser and x86-64 decoder."""
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import pe_inspect
import x64_decode


def _build_synthetic_pe(exports=(), forwarder=None, imports=(), pdata=(), machine=0x8664, magic=0x20B):
    data = bytearray(0x2000)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\x00\x00"
    opt_size = 240 if magic == 0x20B else 224
    struct.pack_into("<HHIIIHH", data, 0x84, machine, 2, 0, 0, 0, opt_size, 0x2022)
    opt = 0x98
    struct.pack_into("<H", data, opt, magic)
    dd_count_off = opt + (108 if magic == 0x20B else 92)
    dd_start = opt + (112 if magic == 0x20B else 96)
    struct.pack_into("<I", data, dd_count_off, 16)
    if exports:
        struct.pack_into("<II", data, dd_start + 0, 0x1000, 0x300)  # Export dir
    if imports:
        struct.pack_into("<II", data, dd_start + 8, 0x1400, 0x200)  # Import dir
    if pdata:
        struct.pack_into("<II", data, dd_start + 24, 0x3000, len(pdata) * 12)  # Exception dir

    sec = opt + opt_size
    # Section 0: .text (RVA 0x1000, raw 0x400, size 0x1000, vsize 0x1200 -> 0x200 virtual zero tail)
    data[sec:sec + 8] = b".text\x00\x00\x00"
    struct.pack_into("<IIII", data, sec + 8, 0x1200, 0x1000, 0x1000, 0x400)
    struct.pack_into("<I", data, sec + 36, 0x60000020)
    # Section 1: .pdata (RVA 0x3000, raw 0x1400, size 0x400)
    sec1 = sec + 40
    data[sec1:sec1 + 8] = b".pdata\x00\x00"
    struct.pack_into("<IIII", data, sec1 + 8, 0x400, 0x3000, 0x400, 0x1400)
    struct.pack_into("<I", data, sec1 + 36, 0x40000040)

    if exports:
        n = len(exports)
        struct.pack_into("<IIHHIIIIIII", data, 0x400, 0, 0, 0, 0, 0x1040, 1, n, n, 0x1080, 0x10C0, 0x1100)
        data[0x440:0x449] = b"unit.dll\x00"
        str_pos = 0x540
        for idx, name in enumerate(exports):
            if forwarder and name == forwarder[0]:
                fwd_rva = 0x1000 + (str_pos - 0x400)
                fwd_bytes = forwarder[1].encode("ascii") + b"\x00"
                data[str_pos:str_pos + len(fwd_bytes)] = fwd_bytes
                str_pos += len(fwd_bytes)
                struct.pack_into("<I", data, 0x480 + idx * 4, fwd_rva)
            else:
                struct.pack_into("<I", data, 0x480 + idx * 4, 0x1800 + idx * 16)
            name_rva = 0x1000 + (str_pos - 0x400)
            name_bytes = name.encode("ascii") + b"\x00"
            data[str_pos:str_pos + len(name_bytes)] = name_bytes
            str_pos += len(name_bytes)
            struct.pack_into("<I", data, 0x4C0 + idx * 4, name_rva)
            struct.pack_into("<H", data, 0x500 + idx * 2, idx)

    if imports:
        str_pos = 0x900
        for idx, dll in enumerate(imports):
            name_rva = 0x1000 + (str_pos - 0x400)
            dll_bytes = dll.encode("ascii") + b"\x00"
            data[str_pos:str_pos + len(dll_bytes)] = dll_bytes
            str_pos += len(dll_bytes)
            struct.pack_into("<IIIII", data, 0x800 + idx * 20, 0x1900, 0, 0, name_rva, 0x1940)

    for idx, (begin, end, unwind) in enumerate(pdata):
        struct.pack_into("<III", data, 0x1400 + idx * 12, begin, end, unwind)

    return bytes(data)


class PeInspectTests(unittest.TestCase):
    def test_valid_pe_exports_imports_pdata_and_zero_tail(self):
        raw = _build_synthetic_pe(
            exports=("Alpha", "Forwarded"),
            forwarder=("Forwarded", "KERNEL32.Sleep"),
            imports=("KERNEL32.dll", "bcrypt.dll"),
            pdata=((0x1800, 0x1840, 0x2100), (0x1850, 0x1890, 0x2120)),
        )
        pe = pe_inspect.PEImage(raw)
        self.assertEqual(pe.machine, pe_inspect.IMAGE_FILE_MACHINE_AMD64)
        self.assertEqual(pe.magic, pe_inspect.IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        exps = {e.name: e for e in pe.exports()}
        self.assertEqual(set(exps), {b"Alpha", b"Forwarded"})
        self.assertIsNone(exps[b"Alpha"].forwarder)
        self.assertEqual(exps[b"Forwarded"].forwarder, b"KERNEL32.Sleep")
        self.assertEqual(pe.imports(), [b"KERNEL32.dll", b"bcrypt.dll"])
        self.assertEqual([(f.begin_address, f.end_address) for f in pe.exception_functions()],
                         [(0x1800, 0x1840), (0x1850, 0x1890)])
        # Virtual zero-fill region past raw_size inside .text (0x2000..0x2200)
        self.assertEqual(pe.get_data(0x2000, 8), bytes(8))
        self.assertEqual(pe.get_data(0x21F8, 8), bytes(8))

    def test_rejects_malformed_images(self):
        for bad in (b"", b"NOTPE" * 20, b"MZ" + bytes(0x100)):
            with self.assertRaises(pe_inspect.PEFormatError):
                pe_inspect.PEImage(bad)


class X64DecodeTests(unittest.TestCase):
    def test_prologue_stack_allocation_imm8_imm32_and_chkstk(self):
        # push rbp; sub rsp, 0x20
        insns_small = x64_decode.disasm(bytes.fromhex("55 48 83 ec 20 c3"), 0x1000)
        self.assertEqual(x64_decode.stack_allocation_bytes(insns_small), 0x20)
        # sub rsp, 0x2b8
        insns_med = x64_decode.disasm(bytes.fromhex("48 81 ec b8 02 00 00 c3"), 0x1000)
        self.assertEqual(x64_decode.stack_allocation_bytes(insns_med), 0x2B8)
        # mov eax, 0x2000; call rel32; sub rsp, rax
        insns_probe = x64_decode.disasm(bytes.fromhex("b8 00 20 00 00 e8 00 00 00 00 48 29 c4 c3"), 0x1000)
        self.assertEqual(x64_decode.stack_allocation_bytes(insns_probe), 0x2000)

    def test_rip_relative_load_and_test_slot_detection(self):
        # 0x1000: mov rax, [rip + 0x100] (7 bytes -> target 0x1107)
        # 0x1007: test rax, rax (3 bytes)
        # 0x100a: mov r11, [rip + 0x200] (7 bytes -> target 0x1211)
        # 0x1011: test r11, r11 (3 bytes)
        # 0x1014: mov rcx, [rip + 0x300] (7 bytes -> target 0x131b); test rdx, rdx (mismatch -> ignored)
        code = bytes.fromhex(
            "48 8b 05 00 01 00 00"
            "48 85 c0"
            "4c 8b 1d 00 02 00 00"
            "4d 85 db"
            "48 8b 0d 00 03 00 00"
            "48 85 d2"
            "c3"
        )
        insns = x64_decode.disasm(code, 0x1000)
        self.assertEqual(len(insns), 7)
        self.assertEqual(x64_decode.find_rip_load_then_test_slots(insns), [0x1107, 0x1211])
        self.assertEqual(x64_decode.rip_targets(insns), {0x1107, 0x1211, 0x131B})

    def test_vex_sib_and_f7_group3_lengths(self):
        # vzeroupper (c5 f8 77)
        # vmovaps xmm0, [rip+0x10] (c5 f8 28 05 10 00 00 00) -> target 0x1003 + 8 + 0x10 = 0x101b
        # test dword ptr [rsp+0x20], 0x12345678 (f7 44 24 20 78 56 34 12)
        # movabs rax, 0x1122334455667788 (48 b8 ...)
        code = bytes.fromhex(
            "c5 f8 77"
            "c5 f8 28 05 10 00 00 00"
            "f7 44 24 20 78 56 34 12"
            "48 b8 88 77 66 55 44 33 22 11"
        )
        insns = x64_decode.disasm(code, 0x1000)
        self.assertEqual([i.size for i in insns], [3, 8, 8, 10])
        self.assertEqual(insns[1].rip_target, 0x101B)


if __name__ == "__main__":
    unittest.main()
