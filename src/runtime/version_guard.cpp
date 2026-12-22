#include "version_guard.hpp"
#include "core_guard_bytes.hpp"
#include "pickup_reads.hpp"
#include <bcrypt.h>
#include <array>
#include <cstring>
#include <limits>

namespace dying_light::runtime {
namespace {
struct FileCloser {
  HANDLE handle = INVALID_HANDLE_VALUE;
  ~FileCloser() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
struct AlgorithmCloser {
  BCRYPT_ALG_HANDLE handle = nullptr;
  ~AlgorithmCloser() { if (handle) BCryptCloseAlgorithmProvider(handle, 0); }
};
struct HashCloser {
  BCRYPT_HASH_HANDLE handle = nullptr;
  ~HashCloser() { if (handle) BCryptDestroyHash(handle); }
};
struct HeapBuffer {
  void* data = nullptr;
  explicit HeapBuffer(std::size_t bytes) noexcept
      : data(bytes ? HeapAlloc(GetProcessHeap(), 0, bytes) : nullptr) {}
  ~HeapBuffer() { if (data) HeapFree(GetProcessHeap(), 0, data); }
  HeapBuffer(const HeapBuffer&) = delete;
  HeapBuffer& operator=(const HeapBuffer&) = delete;
};
struct InstructionGuard { std::uintptr_t rva; const unsigned char* bytes; std::size_t size; };

struct IdentityCacheEntry {
  HMODULE module = nullptr;
  std::uint64_t fileSize = 0;
  std::uint64_t lastWriteTime = 0;
  bool valid = false;
  bool ok = false;
};
SRWLOCK g_identityCacheLock = SRWLOCK_INIT;
IdentityCacheEntry g_gameCache{};
IdentityCacheEntry g_engineCache{};

bool readModuleFileStamp(HMODULE module, std::uint64_t& fileSize, std::uint64_t& lastWriteTime) noexcept {
  if (!module) return false;
  constexpr DWORD kPathChars = 32768;
  HeapBuffer pathBuf(kPathChars * sizeof(wchar_t));
  if (!pathBuf.data) return false;
  auto* const path = static_cast<wchar_t*>(pathBuf.data);
  const auto size = GetModuleFileNameW(module, path, kPathChars);
  if (size == 0 || size >= kPathChars) return false;
  WIN32_FILE_ATTRIBUTE_DATA attr{};
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &attr)) return false;
  fileSize = (static_cast<std::uint64_t>(attr.nFileSizeHigh) << 32) | attr.nFileSizeLow;
  lastWriteTime = (static_cast<std::uint64_t>(attr.ftLastWriteTime.dwHighDateTime) << 32) |
                  attr.ftLastWriteTime.dwLowDateTime;
  return true;
}

bool validateCachedIdentity(HMODULE module, const char* expectedHex, IdentityCacheEntry& slot) noexcept {
  if (!module) return false;
  std::uint64_t fileSize = 0, lastWrite = 0;
  const bool stamped = readModuleFileStamp(module, fileSize, lastWrite);
  if (stamped) {
    AcquireSRWLockShared(&g_identityCacheLock);
    const bool hit = slot.valid && slot.module == module &&
                     slot.fileSize == fileSize && slot.lastWriteTime == lastWrite;
    const bool cachedOk = slot.ok;
    ReleaseSRWLockShared(&g_identityCacheLock);
    if (hit) return cachedOk;
  }
  char digest[65]{};
  const bool ok = hashLoadedModuleFileHex(module, digest) && std::memcmp(digest, expectedHex, 64) == 0;
  if (stamped) {
    AcquireSRWLockExclusive(&g_identityCacheLock);
    slot = {module, fileSize, lastWrite, true, ok};
    ReleaseSRWLockExclusive(&g_identityCacheLock);
  }
  return ok;
}
}
bool hashLoadedModuleFileHex(HMODULE module, char (&digest)[65]) noexcept {
  digest[0] = '\0';
  if (!module) return false;
  constexpr DWORD kPathChars = 32768;
  constexpr DWORD kChunkBytes = 65536;
  HeapBuffer pathBuf(kPathChars * sizeof(wchar_t));
  if (!pathBuf.data) return false;
  auto* const path = static_cast<wchar_t*>(pathBuf.data);
  const auto size = GetModuleFileNameW(module, path, kPathChars);
  if (size == 0 || size >= kPathChars) return false;
  FileCloser file{CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
  if (file.handle == INVALID_HANDLE_VALUE) return false;
  AlgorithmCloser algorithm;
  if (BCryptOpenAlgorithmProvider(&algorithm.handle, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
  DWORD objectBytes = 0, returned = 0;
  if (BCryptGetProperty(algorithm.handle, BCRYPT_OBJECT_LENGTH,
                        reinterpret_cast<PUCHAR>(&objectBytes), sizeof(objectBytes), &returned, 0) < 0 ||
      returned != sizeof(objectBytes) || objectBytes == 0 || objectBytes > 65536) return false;
  HeapBuffer workBuf(static_cast<std::size_t>(objectBytes) + kChunkBytes);
  if (!workBuf.data) return false;
  auto* const object = static_cast<unsigned char*>(workBuf.data);
  auto* const chunk = object + objectBytes;
  HashCloser hash;
  if (BCryptCreateHash(algorithm.handle, &hash.handle, object, objectBytes, nullptr, 0, 0) < 0) return false;
  DWORD count = 0;
  for (;;) {
    if (!ReadFile(file.handle, chunk, kChunkBytes, &count, nullptr)) return false;
    if (count == 0) break;
    if (BCryptHashData(hash.handle, chunk, count, 0) < 0) return false;
  }
  std::array<unsigned char, 32> bytes{};
  if (BCryptFinishHash(hash.handle, bytes.data(), static_cast<ULONG>(bytes.size()), 0) < 0) return false;
  constexpr char digits[] = "0123456789abcdef";
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    digest[i * 2] = digits[bytes[i] >> 4];
    digest[i * 2 + 1] = digits[bytes[i] & 15];
  }
  digest[64] = '\0';
  return true;
}
bool validateGameIdentity(HMODULE module) noexcept {
  return validateCachedIdentity(module, supportedGameSha256, g_gameCache);
}
bool validateEngineIdentity(HMODULE module) noexcept {
  return validateCachedIdentity(module, supportedEngineSha256, g_engineCache);
}
bool validateOriginalInstructions(HMODULE module) noexcept {
  if (!module) return false;
  const auto base = reinterpret_cast<std::uintptr_t>(module);
  // 原始依据来自正式版实际指令；任一差异均保持原版，不安装半套修改。
  const InstructionGuard guards[] = {
    {addresses::game::world::kIsNightRva, core_guards::kIsNight, sizeof(core_guards::kIsNight)},
    {addresses::game::player::kLocalPlayerGetterRva, core_guards::kLocalPlayerAnchor, 11},
    {addresses::game::core::kSkillReaderRva, core_guards::kSkillReader, sizeof(core_guards::kSkillReader)},
    {addresses::game::core::kRopeTransitionRva, core_guards::kRopeTransition, sizeof(core_guards::kRopeTransition)},
    {addresses::game::core::kRopeUpdateRva, core_guards::kRopeUpdate, sizeof(core_guards::kRopeUpdate)},
    {addresses::game::core::kRopeMaximumRva, core_guards::kRopeMaximum, sizeof(core_guards::kRopeMaximum)},
    {addresses::game::core::kAmmoConsumeRva, core_guards::kAmmoConsume, sizeof(core_guards::kAmmoConsume)}
  };
  for (const auto& guard : guards) {
    if (guard.rva > std::numeric_limits<std::uintptr_t>::max() - base ||
        !pickup_reads::bytesEqual(base + guard.rva, guard.bytes, guard.size)) return false;
  }
  return true;
}
}
