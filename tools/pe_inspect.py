"""Zero-dependency PE32+ (Win64) reader for release verification and artifact checks."""
from dataclasses import dataclass
from pathlib import Path
import struct


IMAGE_FILE_MACHINE_AMD64 = 0x8664
IMAGE_FILE_DLL = 0x2000
IMAGE_NT_OPTIONAL_HDR64_MAGIC = 0x20B
IMAGE_SCN_MEM_EXECUTE = 0x20000000
IMAGE_SCN_MEM_WRITE = 0x80000000

DIR_EXPORT = 0
DIR_IMPORT = 1
DIR_EXCEPTION = 3


class PEFormatError(ValueError):
    """Raised when input bytes are not a valid PE image."""


@dataclass(frozen=True)
class Section:
    name: bytes
    virtual_size: int
    virtual_address: int
    raw_size: int
    raw_offset: int
    characteristics: int

    def contains_rva(self, rva: int) -> bool:
        span = max(self.virtual_size, self.raw_size)
        return self.virtual_address <= rva < self.virtual_address + span


@dataclass(frozen=True)
class ExportSymbol:
    name: bytes | None
    address: int
    forwarder: bytes | None


@dataclass(frozen=True)
class RuntimeFunction:
    begin_address: int
    end_address: int
    unwind_info: int


class PEImage:
    """Minimal read-only PE parser supporting headers, sections, exports, imports and .pdata."""

    def __init__(self, data: bytes):
        self._data = bytes(data)
        size = len(self._data)
        if size < 0x40 or self._data[:2] != b"MZ":
            raise PEFormatError("Missing DOS MZ header")
        pe_offset = struct.unpack_from("<I", self._data, 0x3C)[0]
        if pe_offset + 24 > size or self._data[pe_offset:pe_offset + 4] != b"PE\x00\x00":
            raise PEFormatError("Missing PE signature")
        (
            self.machine,
            num_sections,
            _timestamp,
            _sym_ptr,
            _sym_count,
            opt_size,
            self.characteristics,
        ) = struct.unpack_from("<HHIIIHH", self._data, pe_offset + 4)
        opt_offset = pe_offset + 24
        if opt_size < 2 or opt_offset + opt_size > size:
            raise PEFormatError("Truncated optional header")
        self.magic = struct.unpack_from("<H", self._data, opt_offset)[0]
        if self.magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC:
            dd_count_offset = opt_offset + 108
            dd_start = opt_offset + 112
        elif self.magic == 0x10B:
            dd_count_offset = opt_offset + 92
            dd_start = opt_offset + 96
        else:
            raise PEFormatError(f"Unsupported PE optional magic: {self.magic:#x}")
        self.data_directories: list[tuple[int, int]] = []
        if dd_count_offset + 4 <= opt_offset + opt_size:
            dd_count = min(struct.unpack_from("<I", self._data, dd_count_offset)[0], 16)
            for idx in range(dd_count):
                pos = dd_start + idx * 8
                if pos + 8 > opt_offset + opt_size:
                    break
                self.data_directories.append(struct.unpack_from("<II", self._data, pos))

        sec_offset = opt_offset + opt_size
        if sec_offset + num_sections * 40 > size:
            raise PEFormatError("Truncated section headers")
        self.sections: list[Section] = []
        for idx in range(num_sections):
            pos = sec_offset + idx * 40
            raw_name = self._data[pos:pos + 8]
            vsize, vaddr, rsize, roff = struct.unpack_from("<IIII", self._data, pos + 8)
            chars = struct.unpack_from("<I", self._data, pos + 36)[0]
            self.sections.append(Section(raw_name, vsize, vaddr, rsize, roff, chars))

    @classmethod
    def from_file(cls, path: str | Path) -> "PEImage":
        return cls(Path(path).read_bytes())

    def _directory(self, index: int) -> tuple[int, int]:
        if index < len(self.data_directories):
            return self.data_directories[index]
        return (0, 0)

    def section_by_rva(self, rva: int) -> Section | None:
        for section in self.sections:
            if section.contains_rva(rva):
                return section
        return None

    def rva_to_offset(self, rva: int) -> int | None:
        section = self.section_by_rva(rva)
        if section is None:
            return None
        delta = rva - section.virtual_address
        if delta >= section.raw_size:
            return None
        offset = section.raw_offset + delta
        return offset if offset < len(self._data) else None

    def get_data(self, rva: int, length: int) -> bytes:
        if length <= 0:
            return b""
        out = bytearray()
        cur = rva
        remaining = length
        while remaining > 0:
            section = self.section_by_rva(cur)
            if section is None:
                break
            delta = cur - section.virtual_address
            span = max(section.virtual_size, section.raw_size)
            avail_in_sec = span - delta
            step = min(remaining, avail_in_sec)
            if delta < section.raw_size:
                raw_avail = min(step, section.raw_size - delta)
                off = section.raw_offset + delta
                chunk = self._data[off:off + raw_avail]
                out.extend(chunk)
                if len(chunk) < raw_avail:
                    out.extend(bytes(raw_avail - len(chunk)))
                if step > raw_avail:
                    out.extend(bytes(step - raw_avail))
            else:
                out.extend(bytes(step))
            cur += step
            remaining -= step
        return bytes(out)

    def read_cstr(self, rva: int, limit: int = 512) -> bytes:
        chunk = self.get_data(rva, limit)
        nul = chunk.find(b"\x00")
        if nul < 0:
            raise PEFormatError(f"Unterminated string at RVA {rva:#x}")
        return chunk[:nul]

    def exports(self) -> list[ExportSymbol]:
        dir_rva, dir_size = self._directory(DIR_EXPORT)
        if dir_rva == 0 or dir_size == 0:
            return []
        header = self.get_data(dir_rva, 40)
        if len(header) < 40:
            raise PEFormatError("Truncated export directory")
        (
            _chars,
            _time,
            _major,
            _minor,
            _name_rva,
            _base,
            num_funcs,
            num_names,
            funcs_rva,
            names_rva,
            ords_rva,
        ) = struct.unpack_from("<IIHHIIIIIII", header, 0)
        if num_funcs > 0x10000 or num_names > 0x10000:
            raise PEFormatError("Implausible export table size")
        func_table = self.get_data(funcs_rva, num_funcs * 4)
        name_table = self.get_data(names_rva, num_names * 4)
        ord_table = self.get_data(ords_rva, num_names * 2)
        if len(func_table) < num_funcs * 4 or len(name_table) < num_names * 4 or len(ord_table) < num_names * 2:
            raise PEFormatError("Truncated export tables")
        ordinal_to_name: dict[int, bytes] = {}
        for i in range(num_names):
            name_rva = struct.unpack_from("<I", name_table, i * 4)[0]
            ordinal = struct.unpack_from("<H", ord_table, i * 2)[0]
            if ordinal < num_funcs:
                ordinal_to_name[ordinal] = self.read_cstr(name_rva)
        result: list[ExportSymbol] = []
        for idx in range(num_funcs):
            func_rva = struct.unpack_from("<I", func_table, idx * 4)[0]
            name = ordinal_to_name.get(idx)
            if func_rva == 0 and name is None:
                continue
            forwarder = None
            if dir_rva <= func_rva < dir_rva + dir_size:
                forwarder = self.read_cstr(func_rva)
            result.append(ExportSymbol(name=name, address=func_rva, forwarder=forwarder))
        return result

    def imports(self) -> list[bytes]:
        dir_rva, dir_size = self._directory(DIR_IMPORT)
        if dir_rva == 0 or dir_size == 0:
            return []
        result: list[bytes] = []
        offset = 0
        while offset + 20 <= max(dir_size, offset + 20):
            desc = self.get_data(dir_rva + offset, 20)
            if len(desc) < 20:
                break
            orig_thunk, _time, _fwd, name_rva, first_thunk = struct.unpack_from("<IIIII", desc, 0)
            if orig_thunk == 0 and name_rva == 0 and first_thunk == 0:
                break
            if name_rva == 0:
                raise PEFormatError("Import descriptor missing DLL name RVA")
            result.append(self.read_cstr(name_rva))
            offset += 20
            if len(result) > 4096:
                raise PEFormatError("Implausible import table length")
        return result

    def exception_functions(self) -> list[RuntimeFunction]:
        dir_rva, dir_size = self._directory(DIR_EXCEPTION)
        if dir_rva == 0 or dir_size < 12:
            return []
        raw = self.get_data(dir_rva, dir_size)
        count = len(raw) // 12
        return [
            RuntimeFunction(*struct.unpack_from("<III", raw, i * 12))
            for i in range(count)
        ]
