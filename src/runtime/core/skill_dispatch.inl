// Included inside game_hooks.cpp's private namespace.
// Skill float dispatch: movement (619/621/623), health regen (714/715/716),
// grapple recharge (93), and night durability multiplier (252/324).

float adjustSkillFloat(void* tableObject, std::int32_t id, std::uintptr_t caller, float baseline) {
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  if (!modifiersEnabled()) return baseline;
  if (id == 619 || id == 621 || id == 623)
    return adjustMovementSkill(tableObject, id, caller, baseline, base);
  NativeGuardSite guard = NativeGuardSite::DurabilityCaller;
  const bool durability = (id == 252 || id == 324) && caller == base + GameLayout::durabilityReturnRva;
  const bool cap = id == 714 && caller == base + GameLayout::healthCapReturnRva;
  const bool time = id == 715 && caller == base + GameLayout::healthTimeReturnRva;
  const bool timeMul = id == 716 && caller == base + GameLayout::healthTimeMulReturnRva;
  const bool recharge = id == 93 && caller == base + GameLayout::ropeRechargeReturnRva;
  if (!durability && !cap && !time && !timeMul && !recharge) return baseline;
  if (cap) guard = NativeGuardSite::HealthCapCaller;
  else if (time) guard = NativeGuardSite::HealthTimeCaller;
  else if (timeMul) guard = NativeGuardSite::HealthTimeMulCaller;
  else if (recharge) guard = NativeGuardSite::RopeRechargeCaller;
  const auto player = freshLocalPlayer(base);
  const auto table = player ? freshSkillTable(base, *player) : std::nullopt;
  const auto actualTable = reinterpret_cast<std::uintptr_t>(tableObject);
  const bool healthParam = cap || time || timeMul;
  const auto selectedTable = (player && healthParam && g_healthUpdatePlayer == *player)
      ? freshSelectedSkillTable(base, *player) : std::nullopt;
  // Global tables require an independently proven consumer owner.
  const bool tableOwner = player && (durability ? durabilityOwner(base, actualTable) : recharge ?
      (g_updateController != 0 && isFreshLocalRope(base, g_updateController)) :
      healthParam ? ((table && *table == actualTable) || (selectedTable && *selectedTable == actualTable)) :
      (table && *table == actualTable));
  if (!tableOwner || !isReadableSkillValue(actualTable, id) || !std::isfinite(baseline) ||
      !matchesNativeGuard(base, guard)) {
    g_guardRejects.fetch_add(1, std::memory_order_relaxed);
    return baseline;
  }
  if (cap) {
    if (!matchesNativeGuard(base, NativeGuardSite::HealthCapSentinel)) return baseline;
    // 白天首次受伤后 2.0s 非重置等待窗口内返回 0.0f 抑制回血；窗口期满返回 -1.0f 走 EffectiveMaxHealth 回满。
    g_healthCap.fetch_add(1, std::memory_order_relaxed);
    return g_dayRegenSuppressCap ? 0.0f : -1.0f;
  }
  if (time || timeMul) {
    const auto factor = freshHealthRegenerationFactor(base);
    if (!factor || *factor != 1.0f) {
      g_healthFactorSkips.fetch_add(1, std::memory_order_relaxed);
      return baseline;
    }
    // 只处理已核验 normal factor=1；特殊 preset/伤残分支保留原生流程。
    if (time) {
      g_healthTime.fetch_add(1, std::memory_order_relaxed);
      return static_cast<float>(1.0 / policy::FixedRules::healingMaxHpPerSecond);
    }
    g_healthTimeMul.fetch_add(1, std::memory_order_relaxed);
    return 1.0f;
  }
  const auto phase = currentPhase(base);
  if (!phase.isReadable || phase.phase == policy::WorldPhase::Unknown) {
    g_unknownPhase.fetch_add(1, std::memory_order_relaxed);
    return baseline;
  }
  if (recharge) {
    const auto controller = g_updateController;
    if (controller == 0 || !isFreshLocalRope(base, controller) || baseline <= 0.0f) return baseline;
    const auto cost = rechargeCost(phase, *player, controller);
    const auto beforeSel = freshSelectedSkillSnapshot(base, *player);
    std::uintptr_t maximumAddress = 0;
    float actualNewMaximum = 0.0f;
    if (!beforeSel || beforeSel->table != actualTable ||
        !checkedAddress(base, GameLayout::ropeMaximumRva, maximumAddress) ||
        !readOriginalMaximum(reinterpret_cast<RopeMaximum>(maximumAddress),
                             reinterpret_cast<void*>(controller), &actualNewMaximum)) {
      g_guardRejects.fetch_add(1, std::memory_order_relaxed);
      return baseline;
    }
    // 用真实已学Ultimate恢复原M0；单次采样并比对 selector 快照，避免双倍红黑树扫描。
    const auto pristine = freshRopeBaselineSnapshot(base, *player, actualTable);
    if (!pristine || !sameSelectedSkillSnapshot(*beforeSel, pristine->selected)) return baseline;
    const auto seconds = calibratedRopeRecharge(actualNewMaximum, cost, pristine->originalMaximum);
    const auto freshPhase = currentPhase(base);
    if (!seconds || !modifiersEnabled() || !isFreshLocalRope(base, controller) ||
        !freshPhase.isReadable || freshPhase.phase != phase.phase || freshPhase.worldObject != phase.worldObject) return baseline;
    g_ropeRecharge.fetch_add(1, std::memory_order_relaxed);
    return *seconds;
  }
  if (phase.phase != policy::WorldPhase::Night || baseline < 0.0f || !sameNight(phase, base)) return baseline;
  if (!durabilityOwner(base, actualTable)) return baseline;
  g_durability.fetch_add(1, std::memory_order_relaxed);
  return baseline * static_cast<float>(policy::FixedRules::nightDurabilityLossMultiplier);
}
