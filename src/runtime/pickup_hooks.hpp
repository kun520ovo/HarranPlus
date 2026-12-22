#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <cstdint>
#include "hook_group.hpp"

namespace dying_light::runtime {

inline constexpr std::uint64_t pickupWorkBudgetUs = 2500;

using PickupHookState = HookGroupState;
struct PickupHookDiagnostics {
  PickupHookState state = PickupHookState::NeverStarted;
  bool active = false;
  bool selfPinned = false;
  bool gamePinned = false;
  bool enginePinned = false;
  bool engineIdentityVerified = false;
  bool nativeContextBound = false;
  bool enumerationBound = false;
  bool payloadFilterBound = false;
  bool fullCapacityBound = false;
  bool successReceiptBound = false;
  bool fullBodyCapacityBound = false;
  bool coveragePartial = true;
  std::uint32_t ownedTargets = 0;
  std::uint32_t enabledTargets = 0;
  std::uint32_t activeDetours = 0;
  std::int32_t lastMinHookStatus = 0;
  std::uint64_t originalCalls = 0;
  std::uint64_t tickCalls = 0;
  std::uint64_t nativeContextsBorrowed = 0;
  std::uint64_t scans = 0;
  std::uint64_t candidates = 0;
  std::uint64_t submitted = 0;
  std::uint64_t successfulReceipts = 0;
  std::uint64_t guardRejects = 0;
  std::uint64_t contextSkips = 0;
  std::uint64_t staleSkips = 0;
  std::uint64_t filterSkips = 0;
  std::uint64_t fullCapacitySkips = 0;
  std::uint64_t duplicateSkips = 0;
  std::uint64_t retryLimitSkips = 0;
  std::uint64_t unconfirmedSubmits = 0;
  std::uint64_t generationChanges = 0;
  std::uint64_t recognizedDrops = 0, recognizedBodies = 0, recognizedContainers = 0;
  std::uint64_t classOrIdentitySkips = 0, targetStateSkips = 0;
  std::uint64_t payloadSkips = 0, nativeActionSkips = 0;
  std::uint64_t recognizedHumanCorpses = 0;
  std::uint64_t recognizedBoxItems=0,recognizedComplexBoxes=0;
  std::uint64_t boxOpenRequests=0,boxesOpened=0,boxOpenSkips=0;
  std::uint64_t timeDeferrals=0, maxWorkUs=0, maxUpdateReceipts=0;
  // Append-only internal diagnostics; no change to the public plugin ABI.
  std::array<std::uint64_t, 14> tickSkips{};
  std::uint64_t acceptedTicks=0, acceptedDeltaUs=0, skippedDeltaUs=0;
  std::uint64_t threadHandoffs=0, dueRetries=0, nativeUpdateOverlaps=0, deferredPauseResets=0;
  std::uint64_t positionSkips=0, enumerationSkips=0, teleportSkips=0;
  std::uint64_t distanceSkips=0, coordinateSkips=0;
  std::uint64_t scanIntervalLastMs=0, scanIntervalMaxMs=0;
  bool distanceSampleValid=false, distanceSampleInside=false;
  std::uint64_t distanceSampleSequence=0;
  std::uint64_t distanceSampleScan=0, distanceSampleGeneration=0, distanceSampleAgeMs=0;
  const char* distanceSampleOutcome="unobserved";
  std::int32_t distanceSampleQuery=-1, distanceSampleGate=-1;
  std::int32_t distanceSampleKind=-1, distanceSampleLocalId=-1;
  std::array<float, 3> distancePlayer{}, distanceTarget{};
  std::uint64_t searchRequests=0, searchCompletions=0, searchGateSkips=0;
  std::uint64_t recognizedSpawners=0;
  std::uint64_t recognizedCollectables=0;
  std::uint64_t overBudgetUpdates=0;
  std::uint32_t lastUnconfirmedId=0;
};

// root 先验证游戏文件 SHA59f439..39aa；这里另验 engine 文件、依赖字节及虚槽。
// 固定全天 10.0m，每次本地有效更新扫描。只同步借用当前原生交互上下文。
// 从本地 PlayerDI::UpdateControllers (0xbd9390) 驱动（覆盖步行/游泳/爬梯/滑索等，仅跳过过场与撬锁）。
// 返回 true 只代表静态绑定与自有 hooks 就绪；游戏内行为由实收计数另行验证。
bool startPickupHooks(HMODULE game, HMODULE self) noexcept;
// loader lock 外调用；false 表示仍有在途调用或自有 hook 清理待重试。
bool stopPickupHooks() noexcept;
void setPickupHooksActive(bool active) noexcept;
using PickupGenerationObserver = void (*)(std::uint64_t, GenerationChange) noexcept;
void setPickupGenerationObserver(PickupGenerationObserver observer) noexcept;
PickupHookDiagnostics pickupHookDiagnostics() noexcept;

}  // namespace dying_light::runtime
