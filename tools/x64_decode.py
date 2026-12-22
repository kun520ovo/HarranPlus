"""Zero-dependency x86-64 instruction decoder for ABI and stack-frame artifact checks.

Decodes instruction boundaries, ModRM/SIB/displacement, RIP-relative memory targets,
and the specific prologue / guard sequences inspected by check_pickup_stack.py and
check_skill_abi.py (replacing the external capstone dependency).
"""
from dataclasses import dataclass
import struct


LEGACY_PREFIXES = frozenset((0xF0, 0xF2, 0xF3, 0x2E, 0x36, 0x3E, 0x26, 0x64, 0x65, 0x66, 0x67))

# 1-byte opcodes that have a ModRM byte (64-bit mode).
_OP1_MODRM = frozenset((
    *range(0x00, 0x04), *range(0x08, 0x0C), *range(0x10, 0x14), *range(0x18, 0x1C),
    *range(0x20, 0x24), *range(0x28, 0x2C), *range(0x30, 0x34), *range(0x38, 0x3C),
    0x63, 0x69, 0x6B,
    *range(0x80, 0x90),
    0xC0, 0xC1, 0xC6, 0xC7,
    *range(0xD0, 0xD4), *range(0xD8, 0xE0),
    0xF6, 0xF7, 0xFE, 0xFF,
))
_OP1_IMM8 = frozenset((
    0x04, 0x0C, 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x3C,
    0x6A, 0x6B, *range(0x70, 0x80), 0x80, 0x82, 0x83, 0xA8,
    *range(0xB0, 0xB8), 0xC0, 0xC1, 0xC6, 0xCD,
    0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xEB,
))
_OP1_IMM32_OR_16 = frozenset((
    0x05, 0x0D, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D,
    0x68, 0x69, 0x81, 0xA9, 0xC7, *range(0xB8, 0xC0),
))
_OP1_REL32 = frozenset((0xE8, 0xE9))
_OP1_IMM16 = frozenset((0xC2, 0xCA))

# 2-byte (0F xx) opcodes with NO ModRM byte.
_OP2_NO_MODRM = frozenset((
    0x05, 0x06, 0x07, 0x08, 0x09, 0x0B, 0x0E,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x37,
    *range(0x80, 0x90),  # Jcc rel32
    0xA0, 0xA1, 0xA2, 0xA8, 0xA9, 0xAA,
    *range(0xC8, 0xD0),  # BSWAP r32/r64
))
_OP2_REL32 = frozenset(range(0x80, 0x90))
_OP2_IMM8 = frozenset((
    0x70, 0x71, 0x72, 0x73, 0xA4, 0xAC, 0xBA, 0xC2, 0xC4, 0xC5, 0xC6,
))

REG64_NAMES = (
    "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
    "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
)


@dataclass(frozen=True)
class DecodedInsn:
    address: int
    size: int
    raw: bytes
    opcode_map: int        # 0=1-byte, 1=0F, 2=0F38, 3=0F3A
    opcode: int
    rex: int               # 0 if absent, else 0x40..0x4F
    has_66: bool
    has_modrm: bool
    modrm: int
    disp: int | None
    imm: int | None
    rip_target: int | None  # effective address when [rip + disp32]

    @property
    def rex_w(self) -> bool:
        return bool(self.rex & 0x08)

    @property
    def rex_r(self) -> int:
        return (self.rex >> 2) & 1

    @property
    def rex_b(self) -> int:
        return self.rex & 1

    @property
    def mod(self) -> int:
        return (self.modrm >> 6) & 3

    @property
    def reg(self) -> int:
        return ((self.modrm >> 3) & 7) | (self.rex_r << 3)

    @property
    def rm(self) -> int:
        return (self.modrm & 7) | (self.rex_b << 3)

    def format_short(self) -> str:
        return f"{self.address:x} {self.raw.hex(' ')}"


def _read_u(code: bytes, pos: int, n: int) -> int:
    if pos + n > len(code):
        raise ValueError("Truncated instruction")
    return int.from_bytes(code[pos:pos + n], "little", signed=False)


def _read_s(code: bytes, pos: int, n: int) -> int:
    if pos + n > len(code):
        raise ValueError("Truncated instruction")
    return int.from_bytes(code[pos:pos + n], "little", signed=True)


def decode_one(code: bytes, offset: int, address: int) -> DecodedInsn:
    start = offset
    end = len(code)
    has_66 = False
    has_67 = False
    while offset < end and code[offset] in LEGACY_PREFIXES:
        b = code[offset]
        if b == 0x66:
            has_66 = True
        elif b == 0x67:
            has_67 = True
        offset += 1

    if offset >= end:
        raise ValueError("Empty instruction after prefixes")

    rex = 0
    vex_or_evex = False
    opcode_map = 0
    has_modrm = False
    imm_size = 0
    extra_imm = 0

    b = code[offset]
    if b in (0xC5, 0xC4, 0x62):
        # VEX2 / VEX3 / EVEX in 64-bit mode
        vex_or_evex = True
        if b == 0xC5:
            if offset + 2 >= end:
                raise ValueError("Truncated VEX2")
            opcode_map = 1
            offset += 2
        elif b == 0xC4:
            if offset + 3 >= end:
                raise ValueError("Truncated VEX3")
            opcode_map = code[offset + 1] & 0x1F
            offset += 3
        else:  # 0x62 EVEX
            if offset + 4 >= end:
                raise ValueError("Truncated EVEX")
            opcode_map = code[offset + 1] & 0x03
            offset += 4
        opcode = code[offset]
        offset += 1
        # VZEROUPPER/VZEROALL (0F 77) have no ModRM; virtually all other VEX/EVEX have ModRM.
        has_modrm = not (opcode_map == 1 and opcode == 0x77)
        if opcode_map == 3 or (opcode_map == 1 and opcode in _OP2_IMM8):
            imm_size = 1
    else:
        if 0x40 <= b <= 0x4F:
            rex = b
            offset += 1
            if offset >= end:
                raise ValueError("Truncated REX")
            b = code[offset]

        if b == 0x0F:
            offset += 1
            if offset >= end:
                raise ValueError("Truncated 0F")
            b2 = code[offset]
            offset += 1
            if b2 == 0x38:
                if offset >= end:
                    raise ValueError("Truncated 0F 38")
                opcode_map = 2
                opcode = code[offset]
                offset += 1
                has_modrm = True
            elif b2 == 0x3A:
                if offset >= end:
                    raise ValueError("Truncated 0F 3A")
                opcode_map = 3
                opcode = code[offset]
                offset += 1
                has_modrm = True
                imm_size = 1
            else:
                opcode_map = 1
                opcode = b2
                has_modrm = opcode not in _OP2_NO_MODRM
                if opcode in _OP2_REL32:
                    imm_size = 4
                elif opcode in _OP2_IMM8:
                    imm_size = 1
        else:
            opcode_map = 0
            opcode = b
            offset += 1
            has_modrm = opcode in _OP1_MODRM
            if opcode in _OP1_IMM8:
                imm_size = 1
            elif opcode in _OP1_IMM32_OR_16:
                if (opcode & 0xF8) == 0xB8 and (rex & 0x08):
                    imm_size = 8
                elif has_66 and not (rex & 0x08):
                    imm_size = 2
                else:
                    imm_size = 4
            elif opcode in _OP1_REL32:
                imm_size = 4
            elif opcode in _OP1_IMM16:
                imm_size = 2
            elif opcode == 0xC8:  # ENTER imm16, imm8
                imm_size = 2
                extra_imm = 1
            elif opcode in (0xA0, 0xA1, 0xA2, 0xA3):  # MOV moffs
                imm_size = 4 if has_67 else 8

    modrm = 0
    disp = None
    rip_rel = False
    if has_modrm:
        if offset >= end:
            raise ValueError("Truncated ModRM")
        modrm = code[offset]
        offset += 1
        m_mod = (modrm >> 6) & 3
        m_reg = (modrm >> 3) & 7
        m_rm = modrm & 7

        # Group 3 (F6/F7) TEST r/m, imm has an immediate only when reg is 0 or 1.
        if not vex_or_evex and opcode_map == 0:
            if opcode == 0xF6 and m_reg in (0, 1):
                imm_size = 1
            elif opcode == 0xF7 and m_reg in (0, 1):
                imm_size = 2 if (has_66 and not (rex & 0x08)) else 4

        if m_mod != 3:
            if m_rm == 4:
                if offset >= end:
                    raise ValueError("Truncated SIB")
                sib = code[offset]
                offset += 1
                if m_mod == 0 and (sib & 7) == 5:
                    disp = _read_s(code, offset, 4)
                    offset += 4
            elif m_mod == 0 and m_rm == 5:
                disp = _read_s(code, offset, 4)
                offset += 4
                rip_rel = True
            if m_mod == 1:
                disp = _read_s(code, offset, 1)
                offset += 1
            elif m_mod == 2:
                disp = _read_s(code, offset, 4)
                offset += 4

    imm = None
    if imm_size:
        imm = _read_u(code, offset, imm_size)
        offset += imm_size
    if extra_imm:
        offset += extra_imm

    size = offset - start
    if size <= 0 or offset > end:
        raise ValueError("Decoded past buffer")
    rip_target = (address + size + disp) if rip_rel and disp is not None else None
    return DecodedInsn(
        address=address,
        size=size,
        raw=code[start:offset],
        opcode_map=opcode_map,
        opcode=opcode,
        rex=rex,
        has_66=has_66,
        has_modrm=has_modrm,
        modrm=modrm,
        disp=disp,
        imm=imm,
        rip_target=rip_target,
    )


def disasm(code: bytes, start_address: int) -> list[DecodedInsn]:
    out: list[DecodedInsn] = []
    pos = 0
    end = len(code)
    while pos < end:
        try:
            insn = decode_one(code, pos, start_address + pos)
        except ValueError:
            break
        out.append(insn)
        pos += insn.size
    return out


def stack_allocation_bytes(instructions: list[DecodedInsn], limit: int = 30) -> int:
    """Extract prologue stack allocation (sub rsp, imm / mov eax, imm; ...; sub rsp, rax)."""
    pending_eax: int | None = None
    for insn in instructions[:limit]:
        # mov eax, imm32 (B8 imm32, no REX.W/B, no 66)
        if insn.opcode_map == 0 and insn.opcode == 0xB8 and insn.rex == 0 and not insn.has_66:
            pending_eax = insn.imm
        # sub rsp, imm8 (48 83 EC imm8)
        if (insn.opcode_map == 0 and insn.opcode == 0x83 and insn.rex_w and not insn.rex_b
                and insn.has_modrm and insn.mod == 3 and insn.reg == 5 and insn.rm == 4 and insn.imm is not None):
            val = insn.imm if insn.imm < 0x80 else insn.imm - 0x100
            return val
        # sub rsp, imm32 (48 81 EC imm32)
        if (insn.opcode_map == 0 and insn.opcode == 0x81 and insn.rex_w and not insn.rex_b
                and insn.has_modrm and insn.mod == 3 and insn.reg == 5 and insn.rm == 4 and insn.imm is not None):
            val = struct.unpack("<i", struct.pack("<I", insn.imm))[0]
            return val
        # sub rsp, rax (48 29 C4 or 48 2B E0)
        if insn.opcode_map == 0 and insn.rex_w and insn.has_modrm and insn.mod == 3:
            if (insn.opcode == 0x29 and insn.reg == 0 and insn.rm == 4) or (
                insn.opcode == 0x2B and insn.reg == 4 and insn.rm == 0
            ):
                if pending_eax is not None:
                    return pending_eax
                break
    return 0


def find_rip_load_then_test_slots(instructions: list[DecodedInsn]) -> list[int]:
    """Find `mov reg64, [rip+disp32]; test reg64, reg64` pairs and return their target RVAs."""
    slots: list[int] = []
    for first, second in zip(instructions, instructions[1:]):
        # mov r64, qword ptr [rip + disp32]: REX.W (with optional REX.R), opcode 0x8B, mod=0, rm=5
        if (first.opcode_map == 0 and first.opcode == 0x8B and first.rex_w
                and first.rip_target is not None):
            dst_reg = first.reg
            # test r64, r64: REX.W, opcode 0x85, mod=3, reg == rm == dst_reg
            if (second.opcode_map == 0 and second.opcode == 0x85 and second.rex_w
                    and second.has_modrm and second.mod == 3
                    and second.reg == dst_reg and second.rm == dst_reg):
                slots.append(first.rip_target)
    return slots


def rip_targets(instructions: list[DecodedInsn]) -> set[int]:
    """Return every RIP-relative memory operand target RVA referenced by instructions."""
    return {insn.rip_target for insn in instructions if insn.rip_target is not None}


def normalized_signature(instructions: list[DecodedInsn]) -> tuple:
    """Relocation-invariant instruction sequence signature for matching linked copies of identical objects."""
    sig = []
    for insn in instructions:
        rel_branch = (insn.opcode_map == 0 and insn.opcode in _OP1_REL32) or (
            insn.opcode_map == 1 and insn.opcode in _OP2_REL32
        )
        sig.append((
            insn.size,
            insn.opcode_map,
            insn.opcode,
            insn.rex,
            insn.has_66,
            insn.has_modrm,
            insn.modrm,
            None if insn.rip_target is not None else insn.disp,
            None if rel_branch else insn.imm,
        ))
    return tuple(sig)
