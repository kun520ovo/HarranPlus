// Included inside game_hooks.cpp's private namespace.
// Grapple rope energy calibration, night infinite use, day clamping, and recharge scaling.

std::uint64_t ropeTag(const PhaseSample& phase, std::uintptr_t player,
                      std::uintptr_t controller) noexcept {
  // 仅标量标识，不缓存可解引用的旧对象；每次按当前 fresh 链重算。
  std::uint64_t tag = static_cast<std::uint64_t>(phase.worldObject);
  for (const auto part : {player, controller}) {
    tag ^= static_cast<std::uint64_t>(part) + 0x9e3779b97f4a7c15ULL + (tag << 6U) + (tag >> 2U);
  }
  return tag;
}
void clearCalibration() noexcept {
  // 即使锁被本次原生回调占用，旧标量校准立即失效。
  g_calibrationVersion.fetch_add(1, std::memory_order_acq_rel);
  g_observedRopeCost.store(0.0f, std::memory_order_release);
  if (TryAcquireSRWLockExclusive(&g_calibrationLock)) {
    g_calibration = RopeCalibration{};
    ReleaseSRWLockExclusive(&g_calibrationLock);
  }
}
void saveRopeCalibration(const PhaseSample& phase, std::uintptr_t player,
                          std::uintptr_t controller, float cost) noexcept {
  if (!TryAcquireSRWLockExclusive(&g_calibrationLock)) return;
  if (!modifiersEnabled()) { ReleaseSRWLockExclusive(&g_calibrationLock); return; }
  g_calibration = {g_generation.load(std::memory_order_acquire),
                   g_calibrationVersion.load(std::memory_order_acquire),
                   ropeTag(phase, player, controller), cost};
  g_observedRopeCost.store(cost, std::memory_order_release);
  ReleaseSRWLockExclusive(&g_calibrationLock);
}
float rechargeCost(const PhaseSample& phase, std::uintptr_t player,
                    std::uintptr_t controller) noexcept {
  // 初次消费前采用已证实的当前普通资源 C0=.8/M0=1；消费后使用原计算 C0。
  float cost = 0.8f;
  if (!TryAcquireSRWLockShared(&g_calibrationLock)) return cost;
  if (g_calibration.generation == g_generation.load(std::memory_order_acquire) &&
      g_calibration.version == g_calibrationVersion.load(std::memory_order_acquire) &&
      g_calibration.tag == ropeTag(phase, player, controller) &&
      std::isfinite(g_calibration.cost) && g_calibration.cost > 0.0f) cost = g_calibration.cost;
  ReleaseSRWLockShared(&g_calibrationLock);
  return cost;
}
float adjustRopeCost(void* object, float originalCost) noexcept {
  // callback 位于 transition 原逻辑内，外层读锁覆盖随后桥/trampoline 重放。
  CallScope scope;
  if (!modifiersEnabled() || !std::isfinite(originalCost) || originalCost <= 0.0f) return originalCost;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  const auto controller = reinterpret_cast<std::uintptr_t>(object);
  const auto phase = currentPhase(base);
  const auto player = freshLocalPlayer(base);
  if (!phase.isReadable || phase.phase == policy::WorldPhase::Unknown) {
    g_unknownPhase.fetch_add(1, std::memory_order_relaxed);
    return originalCost;
  }
  if (!player || !isFreshLocalRope(base, controller)) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return originalCost;
  }
  const auto again = currentPhase(base);
  if (!again.isReadable || again.worldObject != phase.worldObject || again.phase != phase.phase) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return originalCost;
  }
  saveRopeCalibration(phase, *player, controller, originalCost);
  g_ropeCostOverrides.fetch_add(1, std::memory_order_relaxed);
  return phase.phase == policy::WorldPhase::Night ? 0.0f : 1.0f;
}

bool readOriginalMaximum(RopeMaximum function, void* controller, float* output) noexcept {
  return hook_common::sehCall(function, output, controller);
}

void synchronizeRope(void* controllerObject) noexcept {
  if (!modifiersEnabled()) return;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  const auto phase = currentPhase(base);
  if (!phase.isReadable || phase.phase == policy::WorldPhase::Unknown) {
    g_unknownPhase.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  const auto controller = reinterpret_cast<std::uintptr_t>(controllerObject);
  const auto player = freshLocalPlayer(base);
  const auto selected = player ? freshSelectedSkillSnapshot(base, *player) : std::nullopt;
  if (!selected || !isReadableSkillValue(selected->table, 92) || !isFreshLocalRope(base, controller) ||
      !matchesNativeGuard(base, NativeGuardSite::RopeMaximum) ||
      !matchesNativeGuard(base, NativeGuardSite::RopeOwnerGetter)) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  std::uintptr_t maximumAddress = 0;
  float maximum = 0.0f, energy = 0.0f;
  std::uint8_t drained = 0;
  if (!checkedAddress(base, GameLayout::ropeMaximumRva, maximumAddress) ||
      !readOriginalMaximum(reinterpret_cast<RopeMaximum>(maximumAddress), controllerObject, &maximum) ||
      !std::isfinite(maximum) || maximum <= 0.0f ||
      !hook_common::readField(controller, GameLayout::ropeEnergyOffset, energy) ||
      !std::isfinite(energy) || energy < 0.0f ||
      !hook_common::readField(controller, GameLayout::ropeDrainedOffset, drained) || drained > 1) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  // 最大值调用和原逻辑之后再次校验，不向换图后的旧对象写入。
  const auto after = currentPhase(base);
  const auto selectedAfter = freshSelectedSkillSnapshot(base, *player);
  if (!selectedAfter || !sameSelectedSkillSnapshot(*selected, *selectedAfter) ||
      !modifiersEnabled() || !isFreshLocalRope(base, controller) ||
      !after.isReadable || after.worldObject != phase.worldObject || after.phase != phase.phase) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  std::uintptr_t energyAddress = 0;
  if (!checkedAddress(controller, GameLayout::ropeEnergyOffset, energyAddress)) return;
  const auto writeRopeEnergy = [](std::uintptr_t addr, float amount, std::uint8_t drainFlag,
                                  std::atomic<std::uint64_t>& counter) noexcept {
    // +40 float 和 +44 单字节，仅触碰已证实的五字节能量窗口。
    std::array<std::uint8_t, sizeof(float) + 1> value{};
    std::memcpy(value.data(), &amount, sizeof(amount));
    value[sizeof(float)] = drainFlag;
    if (writeSelfMemory(addr, value.data(), value.size())) counter.fetch_add(1, std::memory_order_relaxed);
    else g_guardRejects.fetch_add(1, std::memory_order_relaxed);
  };
  if (phase.phase == policy::WorldPhase::Night) {
    if (energy == maximum && drained == 0) return;
    writeRopeEnergy(energyAddress, maximum, 0, g_ropeNight);
  } else if (phase.phase == policy::WorldPhase::Day) {
    const auto limit = std::min(maximum, static_cast<float>(policy::FixedRules::grappleStoredUses));
    // 白天不补满；每次单位扣量后，一次能量可用即解除整池等待。
    const float clamped = std::min(energy, limit);
    const std::uint8_t desiredDrained = clamped < 1.0f ? 1 : 0;
    if (clamped == energy && drained == desiredDrained) return;
    writeRopeEnergy(energyAddress, clamped, desiredDrained, g_ropeDay);
  }
}

__declspec(noinline) void __fastcall hookRopeTransition(void* controller, std::int32_t nextState) {
  CallScope scope;
  original<RopeTransition>(1)(controller, nextState);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  synchronizeRope(controller);
}

__declspec(noinline) void __fastcall hookRopeUpdate(void* controller, float deltaTime) {
  CallScope scope;
  const auto previousController = g_updateController;
  g_updateController = reinterpret_cast<std::uintptr_t>(controller);
  struct UpdateScope {
    std::uintptr_t previous;
    ~UpdateScope() { g_updateController = previous; }
  } updateScope{previousController};
  const bool validDelta = std::isfinite(deltaTime) && deltaTime >= 0.0f;
  if (!validDelta) g_updateController = 0;
  // 入夜前空能量也可用；既保留原 recharge/dt 逻辑，也在返回后重新同步。
  if (validDelta) synchronizeRope(controller);
  original<RopeUpdate>(2)(controller, deltaTime);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (validDelta) synchronizeRope(controller);
}
