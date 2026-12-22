#pragma once
#include "game_bindings.hpp"
#include "hook_group.hpp"
#include "pickup_reads.hpp"
#include "../../third_party/minhook-1.3.4/include/MinHook.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <intrin.h>

#ifndef DLE_RETURN_ADDRESS
#if defined(__clang__) || defined(__GNUC__)
#define DLE_RETURN_ADDRESS() reinterpret_cast<std::uintptr_t>(__builtin_return_address(0))
#else
#define DLE_RETURN_ADDRESS() reinterpret_cast<std::uintptr_t>(_ReturnAddress())
#endif
#endif

namespace dying_light::runtime::hook_common {

struct OwnedHook {
  void* target = nullptr;
  bool created = false;
  bool enabled = false;
};

struct ByteSite {
  std::uintptr_t rva;
  const std::uint8_t* bytes;
  std::size_t size;
};

struct SlotSite {
  std::uintptr_t tableRva;
  std::uintptr_t slot;
  std::uintptr_t functionRva;
};

template<class T>
inline bool readField(std::uintptr_t object, std::uintptr_t offset, T& value) noexcept {
  static_assert(sizeof(T) <= 8, "runtime field reads are scalar only");
  std::uintptr_t address = 0;
  return checkedAddress(object, offset, address) &&
         readSelfMemory(nullptr, address, &value, sizeof(value));
}

inline bool bytesMatch(std::uintptr_t base, std::uintptr_t rva,
                       const std::uint8_t* expected, std::size_t count) noexcept {
  std::uintptr_t address = 0;
  return count != 0 && expected != nullptr && checkedAddress(base, rva, address) &&
         pickup_reads::bytesEqual(address, expected, count);
}

template<std::size_t N>
inline bool bytesMatch(std::uintptr_t base, std::uintptr_t rva,
                       const std::uint8_t (&expected)[N]) noexcept {
  return bytesMatch(base, rva, expected, N);
}

inline bool bytesMatch(std::uintptr_t base, const ByteSite& site) noexcept {
  return bytesMatch(base, site.rva, site.bytes, site.size);
}

template<std::size_t N>
inline bool bytesMatchAll(std::uintptr_t base, const ByteSite (&sites)[N]) noexcept {
  for (const auto& site : sites) if (!bytesMatch(base, site)) return false;
  return true;
}

inline bool vptrMatch(std::uintptr_t object, std::uintptr_t base, std::uintptr_t rva) noexcept {
  std::uintptr_t expected = 0, actual = 0;
  return checkedAddress(base, rva, expected) && readField(object, 0, actual) && actual == expected;
}

inline bool slotMatch(std::uintptr_t base, std::uintptr_t tableRva, std::uintptr_t slot,
                      std::uintptr_t functionRva) noexcept {
  std::uintptr_t table = 0, expected = 0, actual = 0;
  return checkedAddress(base, tableRva, table) && checkedAddress(base, functionRva, expected) &&
         readField(table, slot, actual) && actual == expected;
}

template<std::size_t N>
inline bool slotMatchAll(std::uintptr_t base, const SlotSite (&sites)[N]) noexcept {
  for (const auto& s : sites) if (!slotMatch(base, s.tableRva, s.slot, s.functionRva)) return false;
  return true;
}

inline int memoryExceptionFilter(DWORD code) noexcept {
  return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ||
         code == EXCEPTION_DATATYPE_MISALIGNMENT ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

// Keep SEH invocations in a trivial helper with no C++ destructors inside __try.
template<class Fn, class Out, class... Args>
inline bool sehCall(Fn fn, Out* out, Args... args) noexcept {
  __try {
    *out = fn(args...);
    return true;
  } __except (memoryExceptionFilter(GetExceptionCode())) {
    *out = Out{};
    return false;
  }
}

inline bool pinModule(HMODULE expected, std::uintptr_t address, bool registerReadOnly = false) noexcept {
  HMODULE actual = nullptr;
  const auto pointer = reinterpret_cast<LPCWSTR>(address);
  const bool ok = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                     GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, pointer, &actual) &&
                  actual == expected &&
                  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                     GET_MODULE_HANDLE_EX_FLAG_PIN, pointer, &actual) &&
                  actual == expected;
  if (ok && registerReadOnly) pickup_reads::registerPinnedModule(expected);
  return ok;
}

struct LifecycleGuard {
  std::atomic_flag& flag;
  explicit LifecycleGuard(std::atomic_flag& f) noexcept : flag(f) {}
  ~LifecycleGuard() { flag.clear(std::memory_order_release); }
};

using ::dying_light::runtime::ExclusiveLock;

struct CallGuard {
  SRWLOCK& lock;
  std::atomic<std::uint32_t>& inFlight;
  std::uint32_t& depth;
  bool trackBeforeLock;
  CallGuard(SRWLOCK& l, std::atomic<std::uint32_t>& f, std::uint32_t& d, bool before = false) noexcept
      : lock(l), inFlight(f), depth(d), trackBeforeLock(before) {
    if (trackBeforeLock) inFlight.fetch_add(1, std::memory_order_acq_rel);
    if (depth++ == 0) AcquireSRWLockShared(&lock);
    if (!trackBeforeLock) inFlight.fetch_add(1, std::memory_order_relaxed);
  }
  ~CallGuard() {
    if (!trackBeforeLock) inFlight.fetch_sub(1, std::memory_order_relaxed);
    if (--depth == 0) ReleaseSRWLockShared(&lock);
    if (trackBeforeLock) inFlight.fetch_sub(1, std::memory_order_release);
  }
};

inline void updateCounts(const OwnedHook* hooks, std::size_t count,
                         std::atomic<std::uint32_t>& ownedCount,
                         std::atomic<std::uint32_t>& enabledCount) noexcept {
  std::uint32_t created = 0, enabled = 0;
  for (std::size_t i = 0; i < count; ++i) {
    if (hooks[i].created) ++created;
    if (hooks[i].enabled) ++enabled;
  }
  ownedCount.store(created, std::memory_order_release);
  enabledCount.store(enabled, std::memory_order_release);
}

inline bool disableOwned(OwnedHook* hooks, std::size_t count,
                         std::atomic<std::int32_t>& lastStatus,
                         std::atomic<std::uint32_t>& ownedCount,
                         std::atomic<std::uint32_t>& enabledCount,
                         bool reverse = false, bool stopOnError = false) noexcept {
  bool complete = true;
  for (std::size_t step = 0; step < count; ++step) {
    auto& hook = hooks[reverse ? count - 1 - step : step];
    if (!hook.created || !hook.enabled) continue;
    const auto status = MH_DisableHook(hook.target);
    lastStatus.store(status, std::memory_order_relaxed);
    if (status == MH_OK || status == MH_ERROR_DISABLED) hook.enabled = false;
    else {
      complete = false;
      if (stopOnError) break;
    }
  }
  updateCounts(hooks, count, ownedCount, enabledCount);
  return complete;
}

// Disables and removes in reverse order (per-hook disable -> remove), updating counts.
inline bool cleanOwnedReverse(OwnedHook* hooks, std::atomic<void*>* originals, std::size_t count,
                              std::atomic<std::int32_t>& lastStatus,
                              std::atomic<std::uint32_t>& ownedCount,
                              std::atomic<std::uint32_t>& enabledCount) noexcept {
  bool ok = true;
  for (std::size_t i = count; i-- != 0;) {
    auto& hook = hooks[i];
    if (hook.enabled) {
      const auto status = MH_DisableHook(hook.target);
      lastStatus.store(status, std::memory_order_relaxed);
      if (status == MH_OK || status == MH_ERROR_DISABLED) {
        hook.enabled = false;
        enabledCount.fetch_sub(1, std::memory_order_release);
      } else {
        ok = false;
        continue;
      }
    }
    if (hook.created) {
      const auto status = MH_RemoveHook(hook.target);
      lastStatus.store(status, std::memory_order_relaxed);
      if (status == MH_OK || status == MH_ERROR_NOT_CREATED) {
        hook.created = false;
        ownedCount.fetch_sub(1, std::memory_order_release);
        originals[i].store(nullptr, std::memory_order_release);
      } else {
        ok = false;
      }
    }
  }
  return ok;
}

inline bool removeCreated(OwnedHook* hooks, std::atomic<void*>* originals, std::size_t count,
                          std::atomic<std::int32_t>& lastStatus,
                          std::atomic<std::uint32_t>& ownedCount,
                          std::atomic<std::uint32_t>& enabledCount,
                          bool clearBeforeRemove = true) noexcept {
  bool complete = true;
  for (std::size_t i = 0; i < count; ++i) {
    auto& hook = hooks[i];
    if (!hook.created) continue;
    void* old = clearBeforeRemove ? originals[i].exchange(nullptr, std::memory_order_acq_rel) : nullptr;
    const auto status = MH_RemoveHook(hook.target);
    lastStatus.store(status, std::memory_order_relaxed);
    if (status == MH_OK || status == MH_ERROR_NOT_CREATED) {
      hook.created = false;
      if (!clearBeforeRemove) originals[i].store(nullptr, std::memory_order_release);
    } else {
      if (clearBeforeRemove) originals[i].store(old, std::memory_order_release);
      complete = false;
    }
  }
  updateCounts(hooks, count, ownedCount, enabledCount);
  return complete;
}

inline bool createOwned(const char* /*group*/, OwnedHook* hooks, std::atomic<void*>* originals,
                        void* const* targets, void* const* detours, std::size_t count,
                        std::atomic<std::int32_t>& lastStatus,
                        bool requireTrampoline = true) noexcept {
  for (std::size_t i = 0; i < count; ++i) {
    if (!targets[i]) return false;
    hooks[i].target = targets[i];
    void* trampoline = nullptr;
    const auto status = MH_CreateHook(hooks[i].target, detours[i], &trampoline);
    lastStatus.store(status, std::memory_order_relaxed);
    if (status != MH_OK) return false;
    hooks[i].created = true;
    originals[i].store(trampoline, std::memory_order_release);
    if (requireTrampoline && !trampoline) return false;
  }
  return true;
}

inline bool enableOwned(const char* /*group*/, OwnedHook* hooks, std::size_t count,
                        std::atomic<std::int32_t>& lastStatus) noexcept {
  for (std::size_t i = 0; i < count; ++i) {
    const auto status = MH_EnableHook(hooks[i].target);
    lastStatus.store(status, std::memory_order_relaxed);
    if (status != MH_OK) return false;
    hooks[i].enabled = true;
  }
  return true;
}

inline bool installOwned(const char* group, OwnedHook* hooks, std::atomic<void*>* originals,
                         void* const* targets, void* const* detours, std::size_t count,
                         std::atomic<std::int32_t>& lastStatus,
                         std::atomic<std::uint32_t>& ownedCount,
                         std::atomic<std::uint32_t>& enabledCount,
                         bool requireTrampoline = true) noexcept {
  const bool complete =
      createOwned(group, hooks, originals, targets, detours, count, lastStatus, requireTrampoline) &&
      enableOwned(group, hooks, count, lastStatus);
  updateCounts(hooks, count, ownedCount, enabledCount);
  return complete;
}

inline bool initGroupMinHook(const char* /*group*/, std::atomic<std::int32_t>& lastStatus) noexcept {
  const auto status = MH_Initialize();
  lastStatus.store(status, std::memory_order_relaxed);
  return status == MH_OK || status == MH_ERROR_ALREADY_INITIALIZED;
}

inline bool isGroupActive(const std::atomic<bool>& active, const std::atomic<bool>& requested,
                          const std::atomic<bool>& stopRequested,
                          const std::atomic<HookGroupState>& state) noexcept {
  return active.load(std::memory_order_acquire) &&
         requested.load(std::memory_order_acquire) &&
         !stopRequested.load(std::memory_order_acquire) &&
         state.load(std::memory_order_acquire) == HookGroupState::Running;
}

inline void setGroupActive(bool enabled, const std::atomic<bool>& stopRequested,
                           std::atomic<bool>& requestedActive, std::atomic<bool>& active,
                           const std::atomic<HookGroupState>& state) noexcept {
  const bool requested = enabled && !stopRequested.load(std::memory_order_acquire);
  requestedActive.store(requested, std::memory_order_release);
  active.store(requested && state.load(std::memory_order_acquire) == HookGroupState::Running,
               std::memory_order_release);
}

template<class PreRemove>
inline bool removeGroupOwned(OwnedHook* hooks, std::atomic<void*>* originals, std::size_t count,
                             SRWLOCK& callLock, const std::atomic<std::uint32_t>& inFlight,
                             std::atomic<std::int32_t>& lastStatus,
                             std::atomic<std::uint32_t>& ownedCount,
                             std::atomic<std::uint32_t>& enabledCount,
                             bool reverseDisable, bool checkInFlight, bool clearBeforeRemove,
                             PreRemove&& preRemove) noexcept {
  if (!disableOwned(hooks, count, lastStatus, ownedCount, enabledCount, reverseDisable) ||
      !TryAcquireSRWLockExclusive(&callLock)) {
    return false;
  }
  if ((checkInFlight && inFlight.load(std::memory_order_acquire) != 0) || !preRemove()) {
    ReleaseSRWLockExclusive(&callLock);
    return false;
  }
  const bool complete = removeCreated(hooks, originals, count, lastStatus, ownedCount, enabledCount,
                                      clearBeforeRemove);
  ReleaseSRWLockExclusive(&callLock);
  return complete;
}

inline bool removeGroupOwned(OwnedHook* hooks, std::atomic<void*>* originals, std::size_t count,
                             SRWLOCK& callLock, const std::atomic<std::uint32_t>& inFlight,
                             std::atomic<std::int32_t>& lastStatus,
                             std::atomic<std::uint32_t>& ownedCount,
                             std::atomic<std::uint32_t>& enabledCount,
                             bool reverseDisable = false, bool checkInFlight = false,
                             bool clearBeforeRemove = true) noexcept {
  return removeGroupOwned(hooks, originals, count, callLock, inFlight, lastStatus, ownedCount,
                          enabledCount, reverseDisable, checkInFlight, clearBeforeRemove,
                          []() noexcept { return true; });
}

template<class RemoveFn>
inline bool stopGroupLifecycle(std::atomic<bool>& stopRequested, std::atomic<bool>& requestedActive,
                               std::atomic<bool>& active, std::atomic_flag& lifecycleBusy,
                               std::atomic<HookGroupState>& state, RemoveFn&& removeFn,
                               bool allowAlreadyStopped = true) noexcept {
  stopRequested.store(true, std::memory_order_release);
  requestedActive.store(false, std::memory_order_release);
  active.store(false, std::memory_order_release);
  if (lifecycleBusy.test_and_set(std::memory_order_acquire)) return false;
  LifecycleGuard lifecycle(lifecycleBusy);
  const auto current = state.load(std::memory_order_acquire);
  if (current == HookGroupState::NeverStarted ||
      (allowAlreadyStopped && current == HookGroupState::Stopped)) {
    return true;
  }
  state.store(HookGroupState::Stopping, std::memory_order_release);
  if (!removeFn()) return false;
  state.store(HookGroupState::Stopped, std::memory_order_release);
  return true;
}

template<class Diagnostics>
inline void fillCommonDiagnostics(Diagnostics& out, const std::atomic<HookGroupState>& state,
                                  bool activeVal, const std::atomic<bool>& selfPinned,
                                  const std::atomic<std::uint32_t>& ownedCount,
                                  const std::atomic<std::uint32_t>& enabledCount,
                                  const std::atomic<std::uint32_t>& inFlight,
                                  const std::atomic<std::int32_t>& lastStatus,
                                  std::uint64_t originalCalls) noexcept {
  out.state = state.load(std::memory_order_acquire);
  out.active = activeVal;
  out.selfPinned = selfPinned.load(std::memory_order_acquire);
  out.ownedTargets = ownedCount.load(std::memory_order_acquire);
  out.enabledTargets = enabledCount.load(std::memory_order_acquire);
  out.activeDetours = inFlight.load(std::memory_order_acquire);
  out.lastMinHookStatus = lastStatus.load(std::memory_order_relaxed);
  out.originalCalls = originalCalls;
}

}  // namespace dying_light::runtime::hook_common
