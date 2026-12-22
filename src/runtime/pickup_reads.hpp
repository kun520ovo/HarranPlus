#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <cstring>
#include <limits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace dying_light::runtime::pickup_reads {
// Thread-local readable-region cache (never caches page contents).
// Object identity, inventory and receipts are always read afresh from live
// memory; this table only caches VirtualQuery readable virtual ranges to avoid
// repeated kernel syscalls while preserving PAGE_GUARD and unmapped rejection.
struct Range {
  std::uintptr_t start = 0;
  std::uintptr_t end = 0;
};

struct Pages {
  Range lastRange{};
  std::uint64_t epoch = 0;
  std::array<Range, 16> ranges{};
  unsigned replace = 0;
  void clear() noexcept { lastRange = {}; replace = 0; }
};

struct ImageRanges {
  Range last{};
  std::array<Range, 8> entries{};
  unsigned replace = 0;
  void clear() noexcept { last = {}; replace = 0; }
};

inline thread_local Pages* activePages = nullptr;
inline thread_local Pages storage;
// Immutable read-only PE image regions (MEM_IMAGE, PAGE_READONLY /
// PAGE_EXECUTE_READ) from pinned game/engine modules survive per-action heap
// invalidations and are evicted on any SEH fault.
inline thread_local ImageRanges imageRanges;

// Startup-registered read-only sections (.text/.rdata) of pinned game/engine modules.
// Lock-free fast path in readMemory/bytesEqual bypasses VirtualQuery & SEH (at most 4 entries = 1 cache line).
alignas(64) inline std::array<Range, 4> g_pinnedReadOnly{};
inline std::atomic<std::size_t> g_pinnedReadOnlyCount{0};
inline SRWLOCK g_pinnedReadOnlyLock = SRWLOCK_INIT;

inline bool isPinnedReadOnly(std::uintptr_t address, std::size_t count) noexcept {
  const auto n = g_pinnedReadOnlyCount.load(std::memory_order_acquire);
  for (std::size_t i = 0; i < n; ++i) {
    const auto& r = g_pinnedReadOnly[i];
    if (address >= r.start && address < r.end && count <= r.end - address) return true;
  }
  return false;
}

inline bool isTrackedReadOnlySectionName(const BYTE (&name)[IMAGE_SIZEOF_SHORT_NAME]) noexcept {
  return std::memcmp(name, ".text\0\0\0", IMAGE_SIZEOF_SHORT_NAME) == 0 ||
         std::memcmp(name, ".rdata\0\0", IMAGE_SIZEOF_SHORT_NAME) == 0;
}

inline bool verifyImageRangeReadOnly(std::uintptr_t start, std::uintptr_t end) noexcept {
  std::uintptr_t cursor = start;
  while (cursor < end) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi)) != sizeof(mbi) ||
        mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE || (mbi.Protect & PAGE_GUARD)) return false;
    const DWORD bp = mbi.Protect & 0xffu;
    if (bp != PAGE_READONLY && bp != PAGE_EXECUTE_READ) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    if (mbi.RegionSize == 0 || mbi.RegionSize > std::numeric_limits<std::uintptr_t>::max() - base) return false;
    const auto next = base + mbi.RegionSize;
    if (next <= cursor) return false;
    cursor = next;
  }
  return true;
}

inline void registerPinnedModule(HMODULE module) noexcept {
  if (!module) return;
  const auto base = reinterpret_cast<std::uintptr_t>(module);
  MEMORY_BASIC_INFORMATION hdrInfo{};
  if (VirtualQuery(reinterpret_cast<const void*>(base), &hdrInfo, sizeof(hdrInfo)) != sizeof(hdrInfo) ||
      hdrInfo.State != MEM_COMMIT || hdrInfo.Type != MEM_IMAGE || (hdrInfo.Protect & PAGE_GUARD)) return;
  const auto hdrBase = reinterpret_cast<std::uintptr_t>(hdrInfo.BaseAddress);
  if (hdrInfo.RegionSize == 0 || hdrInfo.RegionSize > std::numeric_limits<std::uintptr_t>::max() - hdrBase) return;
  const auto hdrEnd = hdrBase + hdrInfo.RegionSize;
  if (base < hdrBase || hdrEnd - base < sizeof(IMAGE_DOS_HEADER)) return;
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
      dos->e_lfanew > 0x1000) return;
  const auto ntAddr = base + static_cast<std::uintptr_t>(dos->e_lfanew);
  if (ntAddr < hdrBase || ntAddr >= hdrEnd || hdrEnd - ntAddr < sizeof(IMAGE_NT_HEADERS)) return;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(ntAddr);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return;
  const auto* sec = IMAGE_FIRST_SECTION(nt);
  const auto secAddr = reinterpret_cast<std::uintptr_t>(sec);
  const std::size_t numSec = nt->FileHeader.NumberOfSections;
  if (secAddr < hdrBase || secAddr > hdrEnd || numSec > (hdrEnd - secAddr) / sizeof(IMAGE_SECTION_HEADER)) return;
  AcquireSRWLockExclusive(&g_pinnedReadOnlyLock);
  auto count = g_pinnedReadOnlyCount.load(std::memory_order_relaxed);
  for (std::size_t i = 0; i < numSec && count < g_pinnedReadOnly.size(); ++i) {
    if (!isTrackedReadOnlySectionName(sec[i].Name)) continue;
    const DWORD ch = sec[i].Characteristics;
    if ((ch & IMAGE_SCN_MEM_READ) == 0 || (ch & IMAGE_SCN_MEM_WRITE) != 0 ||
        (ch & IMAGE_SCN_MEM_DISCARDABLE) != 0) continue;
    const std::size_t vsize = sec[i].Misc.VirtualSize;
    if (vsize == 0) continue;
    const std::uintptr_t start = base + sec[i].VirtualAddress;
    const std::uintptr_t end = start + vsize;
    if (end <= start || !verifyImageRangeReadOnly(start, end)) continue;
    bool dup = false;
    for (std::size_t j = 0; j < count; ++j) {
      if (g_pinnedReadOnly[j].start == start && g_pinnedReadOnly[j].end == end) { dup = true; break; }
    }
    if (!dup) g_pinnedReadOnly[count++] = {start, end};
  }
  g_pinnedReadOnlyCount.store(count, std::memory_order_release);
  ReleaseSRWLockExclusive(&g_pinnedReadOnlyLock);
}

struct Scope {
  Pages* previous = activePages;
  Scope() noexcept {
    if (!previous) { storage.clear(); storage.epoch = 0; }
    activePages = &storage;
  }
  ~Scope() {
    activePages = previous;
    if (!previous) { storage.clear(); storage.epoch = 0; }
  }
};

inline void invalidate() noexcept {
  storage.clear();
  if (activePages && activePages != &storage) activePages->clear();
}

#ifdef _WIN32
inline bool contains(const Range& range, std::uintptr_t address, std::size_t count) noexcept {
  return range.start != 0 && address >= range.start && address < range.end &&
         count <= range.end - address;
}

inline bool overlaps(const Range& range, std::uintptr_t address, std::size_t count) noexcept {
  return range.start != 0 && address < range.end &&
         (range.start <= address || range.start - address < count);
}

inline bool queryRegion(std::uintptr_t address, Range& out, bool& readOnlyImage) noexcept {
  MEMORY_BASIC_INFORMATION info{};
  if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) != sizeof(info) ||
      info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD)) return false;
  constexpr DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                             PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
  if ((info.Protect & readable) == 0 || info.RegionSize == 0) return false;
  const auto base = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
  if (info.RegionSize > std::numeric_limits<std::uintptr_t>::max() - base) return false;
  const auto end = base + info.RegionSize;
  if (address < base || address >= end) return false;
  out = {base, end};
  const DWORD baseProtect = info.Protect & 0xffu;
  readOnlyImage = info.Type == MEM_IMAGE &&
                  (baseProtect == PAGE_READONLY || baseProtect == PAGE_EXECUTE_READ);
  return true;
}

// On x86_64-windows-gnu without -fasync-exceptions, Clang only attaches Win64
// SEH handlers to call sites inside __try. Route the memory read through a
// volatile function pointer to a tiny scalar-specialized leaf helper so SEH
// catches faults at -O0/-O1/-O2 without CRT memcpy overhead on 1/2/4/8B reads.
inline void rawCopyImpl(void* dest, const void* source, std::size_t size) noexcept {
  switch (size) {
    case 8: std::memcpy(dest, source, 8); return;
    case 4: std::memcpy(dest, source, 4); return;
    case 1: *static_cast<std::uint8_t*>(dest) = *static_cast<const std::uint8_t*>(source); return;
    case 2: std::memcpy(dest, source, 2); return;
    default: std::memcpy(dest, source, size); return;
  }
}
using CopyBytes = void (*)(void*, const void*, std::size_t);
inline CopyBytes volatile copyBytes = &rawCopyImpl;
inline int rawCmpImpl(const void* a, const void* b, std::size_t size) noexcept {
  const auto* p = static_cast<const std::uint8_t*>(a);
  const auto* q = static_cast<const std::uint8_t*>(b);
  while (size >= 8) {
    std::uint64_t x = 0, y = 0;
    std::memcpy(&x, p, 8); std::memcpy(&y, q, 8);
    if (x != y) return 1;
    p += 8; q += 8; size -= 8;
  }
  if (size >= 4) {
    std::uint32_t x = 0, y = 0;
    std::memcpy(&x, p, 4); std::memcpy(&y, q, 4);
    if (x != y) return 1;
    p += 4; q += 4; size -= 4;
  }
  while (size--) if (*p++ != *q++) return 1;
  return 0;
}
using CmpBytes = int (*)(const void*, const void*, std::size_t);
inline CmpBytes volatile cmpBytes = &rawCmpImpl;

__declspec(noinline) inline bool copyReadable(const void* source, void* dest, std::size_t size) noexcept {
  __try {
    copyBytes(dest, source, size);
    return true;
  } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
               GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ||
               GetExceptionCode() == EXCEPTION_GUARD_PAGE) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
    return false;
  }
}

__declspec(noinline) inline bool compareReadable(const void* source, const void* expected,
                                                 std::size_t size, bool* matched) noexcept {
  __try {
    *matched = cmpBytes(source, expected, size) == 0;
    return true;
  } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
               GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ||
               GetExceptionCode() == EXCEPTION_GUARD_PAGE) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
    *matched = false;
    return false;
  }
}

template<std::size_t N>
inline void rememberRange(std::array<Range, N>& entries, unsigned& replace, Range& last, const Range& region) noexcept {
  static_assert(N > 0 && (N & (N - 1)) == 0);
  last = region;
  const auto used = replace < N ? replace : N;
  for (std::size_t index = 0; index < used; ++index) {
    const auto& entry = entries[index];
    if (entry.start == region.start && entry.end == region.end) return;
  }
  entries[replace++ & (N - 1u)] = region;
}

template<std::size_t N>
inline bool cachedRange(const std::array<Range, N>& entries, unsigned replace, Range& last,
                        std::uintptr_t address, std::size_t count) noexcept {
  const auto used = replace < N ? replace : N;
  for (std::size_t index = 0; index < used; ++index) {
    if (!contains(entries[index], address, count)) continue;
    last = entries[index];
    return true;
  }
  return false;
}

inline bool ensureRange(Pages& cache, std::uintptr_t address, std::size_t count) noexcept {
  if (contains(cache.lastRange, address, count)) return true;
  if (contains(imageRanges.last, address, count)) return true;
  if (cachedRange(cache.ranges, cache.replace, cache.lastRange, address, count) ||
      cachedRange(imageRanges.entries, imageRanges.replace, imageRanges.last, address, count)) return true;
  std::uintptr_t cursor = address;
  std::size_t remaining = count;
  while (remaining > 0) {
    Range region{};
    bool image = false;
    if (!queryRegion(cursor, region, image)) return false;
    if (image) rememberRange(imageRanges.entries, imageRanges.replace, imageRanges.last, region);
    else rememberRange(cache.ranges, cache.replace, cache.lastRange, region);
    const auto available = region.end - cursor;
    if (remaining <= available) return true;
    cursor = region.end;
    remaining -= available;
  }
  return true;
}

inline void evictRange(Pages& cache, std::uintptr_t address, std::size_t count) noexcept {
  if (overlaps(cache.lastRange, address, count)) cache.lastRange = {};
  for (auto& r : cache.ranges) if (overlaps(r, address, count)) r = {};
  if (overlaps(imageRanges.last, address, count)) imageRanges.last = {};
  for (auto& r : imageRanges.entries) if (overlaps(r, address, count)) r = {};
}

inline Pages& currentCache() noexcept {
  if (activePages) return *activePages;
  // Expire ambient readable-region entries every ~16 ms (~1 frame) so freed
  // heap pages recycled across map loads or reloads never stay cached.
  const auto tick = (GetTickCount64() >> 4) + 1u;
  if (storage.epoch != tick) {
    storage.clear();
    storage.epoch = tick;
  }
  return storage;
}

inline bool readMemory(std::uintptr_t address, void* result, std::size_t count) noexcept {
  if (address < 0x10000u || result == nullptr || count == 0 || count > 65536 ||
      count - 1 > std::numeric_limits<std::uintptr_t>::max() - address) return false;
  if (isPinnedReadOnly(address, count)) {
    std::memcpy(result, reinterpret_cast<const void*>(address), count);
    return true;
  }
  auto& cache = currentCache();
  if (!ensureRange(cache, address, count)) return false;
  if (copyReadable(reinterpret_cast<const void*>(address), result, count)) return true;
  evictRange(cache, address, count);
  return false;
}

template<std::size_t N>
inline bool readBlock(std::uintptr_t address, std::array<std::uint8_t, N>& out) noexcept {
  return readMemory(address, out.data(), N);
}

template<class T, std::size_t N>
inline T fieldAt(const std::array<std::uint8_t, N>& block, std::size_t offset) noexcept {
  static_assert(std::is_trivially_copyable_v<T>);
  T value{};
  std::memcpy(&value, block.data() + offset, sizeof(T));
  return value;
}

inline bool bytesEqual(std::uintptr_t address, const void* expected, std::size_t count) noexcept {
  if (address < 0x10000u || expected == nullptr || count == 0 || count > 65536 ||
      count - 1 > std::numeric_limits<std::uintptr_t>::max() - address) return false;
  if (isPinnedReadOnly(address, count)) {
    return std::memcmp(reinterpret_cast<const void*>(address), expected, count) == 0;
  }
  auto& cache = currentCache();
  if (!ensureRange(cache, address, count)) return false;
  bool matched = false;
  if (compareReadable(reinterpret_cast<const void*>(address), expected, count, &matched)) return matched;
  evictRange(cache, address, count);
  return false;
}
#else
inline bool readMemory(std::uintptr_t, void*, std::size_t) noexcept { return false; }
inline bool bytesEqual(std::uintptr_t, const void*, std::size_t) noexcept { return false; }
#endif
}  // namespace dying_light::runtime::pickup_reads
