#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace dying_light::runtime {

struct ExclusiveLock {
  SRWLOCK* lock;
  explicit ExclusiveLock(SRWLOCK& value) noexcept : lock(&value) { AcquireSRWLockExclusive(lock); }
  ~ExclusiveLock() { ReleaseSRWLockExclusive(lock); }
};

// Unified lifecycle state for every runtime hook group.
enum class HookGroupState : std::uint32_t {
  NeverStarted, Starting, Running, Stopping, Stopped, Failed
};

enum class GenerationReason : std::uint8_t { Session, Pause, Resume, PhaseChange };

struct GenerationChange {
  GenerationReason reason;
  std::uint64_t gapMs;
  constexpr GenerationChange(GenerationReason why = GenerationReason::Session, std::uint64_t gap = 0) noexcept
      : reason(why), gapMs(gap) {}
};

// Uniform summary consumed by the root coordinator (dll_entry.cpp).
struct HookGroupSummary {
  HookGroupState state = HookGroupState::NeverStarted;
  bool selfPinned = false;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t guardRejects = 0;

  bool isOptionalGuardRejection() const noexcept {
    return guardRejects != 0 && !selfPinned && ownedTargets == 0 &&
           enabledTargets == 0 && lastMinHookStatus == 0;
  }
};

// Uniform descriptor table entry driving start/stop/activation/generation-reset
// across all 8 hook groups without hand-copied per-group orchestration.
struct HookGroupDescriptor {
  const char* name;
  bool optionalGuard;
  bool (*start)(HMODULE, HMODULE) noexcept;
  bool (*stop)() noexcept;
  void (*setActive)(bool) noexcept;
  bool (*resetGeneration)(std::uint64_t, GenerationChange) noexcept;
  HookGroupSummary (*summary)() noexcept;
};

template<class Diagnostics>
inline HookGroupSummary makeGroupSummary(const Diagnostics& d, std::uint64_t guardRejects) noexcept {
  return {
    static_cast<HookGroupState>(d.state),
    d.selfPinned,
    d.ownedTargets,
    d.enabledTargets,
    d.lastMinHookStatus,
    guardRejects,
  };
}

}  // namespace dying_light::runtime
