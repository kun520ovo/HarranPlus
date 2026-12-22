// Included inside game_hooks.cpp's private namespace.
// Night movement speed boost (ID 619/621/623/625) and durability owner tracking.

// BB93A0 receives PlayerDI in RCX, then overwrites RSI with the selected table.
// Capture that owner before the native selector; the shared table alone carries
// no consumer ownership. Every nested call replaces this lexical frame.
struct DurabilityFrame {
  std::uintptr_t player = 0;
  SelectedSkillSnapshot selected;
  PhaseSample phase;
  bool valid = false;
};
thread_local DurabilityFrame g_durabilityFrame;
struct DurabilityScope {
  DurabilityFrame saved = g_durabilityFrame;
  explicit DurabilityScope(void* owner) noexcept {
    g_durabilityFrame = {};
    const auto base = g_moduleBase.load();
    const auto player = freshLocalPlayer(base);
    if (!modifiersEnabled() || !player || *player != reinterpret_cast<std::uintptr_t>(owner)) return;
    const auto selected = freshSelectedSkillSnapshot(base, *player);
    const auto phase = currentPhase(base);
    if (selected && phase.isReadable && phase.phase == policy::WorldPhase::Night)
      g_durabilityFrame = {*player, *selected, phase, true};
  }
  ~DurabilityScope() { g_durabilityFrame = saved; }
};
bool durabilityOwner(std::uintptr_t base, std::uintptr_t table) noexcept {
  if (!g_durabilityFrame.valid || g_callDepth == 0 || !modifiersEnabled()) return false;
  const auto selected = freshSelectedSkillSnapshot(base, g_durabilityFrame.player);
  return selected && selected->table == table && sameSelectedSkillSnapshot(*selected, g_durabilityFrame.selected) &&
         sameNight(g_durabilityFrame.phase, base);
}
__declspec(noinline) float __fastcall hookDurabilityOwner(void* player, void* item, float amount) {
  CallScope call;
  DurabilityScope owner(player);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  return original<DurabilityOwner>(kDurabilityIndex)(player, item, amount);
}

// A lexical frame, never retained between native movement evaluations. Unknown
// owners/worlds suspend the effect; nested selectors cannot borrow another frame.
struct MovementFrame {
  std::uintptr_t controller = 0, player = 0;
  SelectedSkillSnapshot skills;
  PhaseSample phase;
  bool eligible = false;
};
thread_local MovementFrame g_movement;

template<class T>
bool movementRead(std::uintptr_t object, std::uintptr_t offset, T& value) noexcept {
  return hook_common::readField(object, offset, value);
}
bool movementIdentity(const MovementFrame& frame, std::uintptr_t base) noexcept {
  const auto local = freshLocalPlayer(base);
  if (!frame.eligible || !local || *local != frame.player) return false;
  std::uintptr_t vtable = 0, owner = 0, slot = 0, carryVtable = 0, carrySlot = 0;
  std::uint32_t carried = 1;
  std::uint8_t active = 0;
  std::uintptr_t duck = 0, duckVtable = 0, duckOwner = 0, aiming = 0;
  std::uint8_t localDuck = 0, remoteDuck = 0, aimingActive = 0;
  float duckTime = 0.0f;
  const auto selected = freshSelectedSkillSnapshot(base, *local);
  // Exact native selector branches: PlayerDuckModule+0x10 is used when
  // PlayerDI+0x50 is set; otherwise +0x24. Reject both crouch and aiming
  // transitions even if the original selector temporarily chooses ID625.
  if (!movementRead(*local, 0x13c8, duck) || !duck ||
      !movementRead(duck, 0, duckVtable) || duckVtable != base + 0x1729488 ||
      !movementRead(duck, 8, duckOwner) || duckOwner != *local ||
      !movementRead(*local, 0x50, localDuck) || localDuck > 1 ||
      !movementRead(duck, 0x10, duckTime) || !std::isfinite(duckTime) ||
      !movementRead(duck, 0x24, remoteDuck) || remoteDuck > 1 ||
      (localDuck ? duckTime > 0.0f : remoteDuck != 0) ||
      !movementRead(*local, 0xc18, aiming) || !aiming ||
      !movementRead(aiming, 0x10, aimingActive) || aimingActive != 0) return false;
  // The original speed selector checks PlayerDI+0x900's empty collection
  // (vslot+0x58 -> B37020 -> count+0x10); carried objects are outside this feature.
  return selected && sameSelectedSkillSnapshot(*selected, frame.skills) &&
         movementRead(frame.controller, 0, vtable) && vtable == base + GameLayout::movementVtableRva &&
         movementRead(vtable, 0x20, slot) && slot == base + 0x144470 &&
         movementRead(frame.controller, 8, owner) && owner == *local &&
         movementRead(frame.controller, 0x10, active) && active == 1 &&
         movementRead(*local, 0x900, carryVtable) && carryVtable == base + 0x1701ce8 &&
         movementRead(carryVtable, 0x58, carrySlot) && carrySlot == base + 0xb37020 &&
         matchesNativeGuard(base, NativeGuardSite::MovementCarryEmpty) &&
         movementRead(*local, 0x910, carried) && carried == 0 &&
         modifiersEnabled() && sameNight(frame.phase, base);
}
MovementFrame movementFrame(std::uintptr_t controller, std::uintptr_t caller,
                            std::uintptr_t base) noexcept {
  MovementFrame frame;
  if (!modifiersEnabled() || caller != base + GameLayout::movementCallerReturnRva ||
      !matchesNativeGuard(base, NativeGuardSite::MovementCaller)) return frame;
  frame.phase = currentPhase(base);
  if (!frame.phase.isReadable || frame.phase.phase != policy::WorldPhase::Night) return frame;
  const auto player = freshLocalPlayer(base);
  const auto selected = player ? freshSelectedSkillSnapshot(base, *player) : std::nullopt;
  if (!player || !selected) return frame;
  frame.controller = controller;
  frame.player = *player;
  frame.skills = *selected;
  frame.eligible = true;
  if (!movementIdentity(frame, base)) frame.eligible = false;
  return frame;
}
struct MovementScope {
  MovementFrame previous = g_movement;
  explicit MovementScope(const MovementFrame& frame) noexcept { g_movement = frame; }
  ~MovementScope() { g_movement = previous; }
};
bool movementTable(std::uintptr_t table, std::int32_t id, std::uintptr_t base) noexcept {
  return table && table == g_movement.skills.table &&
         isReadableSkillValue(table, id) && movementIdentity(g_movement, base);
}
float movementScale(float baseline) noexcept {
  if (!std::isfinite(baseline) || baseline <= 0.0f) return baseline;
  const float result = baseline * policy::FixedRules::nightMovementMultiplier;
  return std::isfinite(result) ? result : baseline;
}
float adjustMovementSkill(void* table, std::int32_t id, std::uintptr_t caller,
                          float baseline, std::uintptr_t base) noexcept {
  const bool sideways = id == 623 && caller == base + GameLayout::movementStrafeReturnRva;
  const bool longitudinal = (id == 619 || id == 621) &&
                            caller == base + GameLayout::movementForwardBackwardReturnRva;
  if ((!sideways && !longitudinal) || !g_movement.eligible ||
      !matchesNativeGuard(base, sideways ? NativeGuardSite::MovementStrafe : NativeGuardSite::MovementForwardBackward) ||
      !movementTable(reinterpret_cast<std::uintptr_t>(table), id, base)) return baseline;
  return movementScale(baseline);
}
__declspec(noinline) void __fastcall hookMovementSelector(void* controller, void* direction,
                                                         float* maximum, float* minimum) {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope call;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  MovementScope scope(movementFrame(reinterpret_cast<std::uintptr_t>(controller), caller, base));
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  original<MovementSelector>(kMovementIndex)(controller, direction, maximum, minimum);
}
float adjustMovementSprint(void* controller, void* entry, float baseline) noexcept {
  // Called only from the original inline ID625 consumer, inside hookMovementSelector.
  if (g_callDepth == 0 || !g_movement.eligible ||
      reinterpret_cast<std::uintptr_t>(controller) != g_movement.controller) return baseline;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  if (!matchesNativeGuard(base, NativeGuardSite::MovementSprintSource) ||
      !movementIdentity(g_movement, base)) return baseline;
  const auto table = g_movement.skills.table;
  std::uintptr_t entries = 0, nativeEntry = 0;
  if (table && movementRead(table, 0, entries) && entries &&
      movementRead(entries, 625 * sizeof(std::uintptr_t), nativeEntry) &&
      nativeEntry == reinterpret_cast<std::uintptr_t>(entry) &&
      movementTable(table, 625, base)) {
    return movementScale(baseline);
  }
  return baseline;
}
