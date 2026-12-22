// Included inside game_hooks.cpp's private namespace.
// Night free ammo, throwables, and injectors + inventory mutation epoch tracking.

std::atomic<std::uint64_t> g_inventoryMutationEpoch{1};
__declspec(noinline) std::int32_t __fastcall hookAmmoConsume(void* walletObject, const void* key,
                                                           std::int32_t amount, std::int32_t context) {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope scope;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  NativeGuardSite callerSite = NativeGuardSite::AmmoCallerOne;
  bool knownCaller = caller == base + GameLayout::ammoReturnOneRva;
  if (caller == base + GameLayout::ammoReturnTwoRva) {
    knownCaller = true;
    callerSite = NativeGuardSite::AmmoCallerTwo;
  }
  if (modifiersEnabled() && knownCaller && amount > 0 && context == -1) {
    const auto phase = currentPhase(base);
    if (!phase.isReadable || phase.phase == policy::WorldPhase::Unknown) {
      g_unknownPhase.fetch_add(1, std::memory_order_relaxed);
    } else if (phase.phase == policy::WorldPhase::Night) {
      const auto player = freshLocalPlayer(base);
      const auto wallet = player ? freshAmmoWallet(base, *player) : std::nullopt;
      if (!wallet || *wallet != reinterpret_cast<std::uintptr_t>(walletObject) ||
          !matchesNativeGuard(base, callerSite)) {
        g_guardRejects.fetch_add(1, std::memory_order_relaxed);
      } else {
        const auto stock = freshAmmoStock(base, *wallet, key);
        if (!stock) g_stockRejects.fetch_add(1, std::memory_order_relaxed);
        else if (modifiersEnabled() && sameNight(phase, base)) {
          // EAX 表示实际移除量，两个确认 caller 忽略它；不伪造创建/库存回执。
          g_ammoNight.fetch_add(1, std::memory_order_relaxed);
          return 0;
        } else g_guardRejects.fetch_add(1, std::memory_order_relaxed);
      }
    }
  }
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  const auto removed = original<AmmoConsume>(3)(walletObject, key, amount, context);
  if (removed > 0) g_inventoryMutationEpoch.fetch_add(1, std::memory_order_relaxed);
  return removed;
}

bool isThrowableAmmoType(std::int32_t type) noexcept {
  // Matches gamedll 0x6f2c60 (IsThrowableItemType, excluding Hook=47) plus MeatJar=112.
  // Explicitly includes 25 (Decoy/firecrackers/fireworks), 26 (Grenade/Water/Fuel),
  // 27 (ThrowableLiquid), 28 (Molotov), 29 (PoisonBomb), 31 (Flare/smoke/airstrike),
  // 40 (ThrowingStar), 41-46 (Dev/Proximity/Mine/MagicWand/ExplosionSeal), etc.
  switch (type) {
    case 14: case 25: case 26: case 27: case 28: case 29: case 30: case 31:
    case 40: case 41: case 42: case 43: case 44: case 45: case 46:
    case 112: case 117: case 118: case 120: case 123: return true;
    default: return false;
  }
}
bool isNightInjectorType(std::int32_t type) noexcept {
  // ItemType_Injector (3): Cloak, Potion_* boosters, MixtureWQ_*, Event_* potions.
  return type == 3;
}
void recordNightRemoveTrace(std::uintptr_t base, std::uintptr_t caller, std::int32_t context,
                            std::int32_t type, std::uint32_t reason) noexcept {
  const std::uint32_t rva = (caller >= base && caller - base <= 0xffffffffu)
      ? static_cast<std::uint32_t>(caller - base) : 0u;
  g_nightRemoveObserved.fetch_add(1, std::memory_order_relaxed);
  g_lastNightRemoveCallerRva.store(rva, std::memory_order_relaxed);
  g_lastNightRemoveContext.store(context, std::memory_order_relaxed);
  g_lastNightRemoveType.store(type, std::memory_order_relaxed);
  g_lastNightRemoveReason.store(reason, std::memory_order_relaxed);
}
struct ThrowFrame {
  std::uintptr_t player = 0, aggregate = 0, main = 0, record = 0, caller = 0;
  PhaseSample phase;
  NativeGuardSite guard = NativeGuardSite::ThrowCallerOne;
  std::int32_t context = 0;
  bool valid = false, childActive = false, occupied = false, injector = false;
};
thread_local ThrowFrame g_throwFrame;
bool throwIdentity(const ThrowFrame& frame, std::uintptr_t base) noexcept {
  if (!frame.valid || !frame.phase.isReadable || frame.phase.phase != policy::WorldPhase::Night ||
      !modifiersEnabled() || !sameNight(frame.phase, base) ||
      !matchesNativeGuard(base, frame.guard) || !matchesNativeGuard(base, NativeGuardSite::MainRemoveWrapper) ||
      !matchesNativeGuard(base, NativeGuardSite::AggregateChild)) return false;
  const auto aggregate = freshInventoryAggregate(base, frame.player);
  const auto main = freshMainWallet(base, frame.player);
  std::uintptr_t aggregateSlot = 0, mainSlot = 0;
  return aggregate && *aggregate == frame.aggregate && main && *main == frame.main &&
         movementRead(base + GameLayout::inventoryVtableRva, 0x48, aggregateSlot) &&
         aggregateSlot == base + GameLayout::aggregateRemoveRva &&
         movementRead(base + GameLayout::mainVtableRva, 0x48, mainSlot) &&
         mainSlot == base + GameLayout::mainRemoveRva &&
         isFreshMainRecord(base, frame.main, frame.record);
}
struct ThrowScope {
  ThrowFrame saved = g_throwFrame;
  ThrowScope(void* object, void* record, std::int32_t context, std::uintptr_t caller) noexcept {
    g_throwFrame = {};
    g_throwFrame.occupied = true;
    // Recursive operations keep their original behavior even if their caller
    // happens to be one of the throw windows; no nested operation borrows TLS.
    if (saved.occupied) return;
    const auto base = g_moduleBase.load();
    ThrowFrame f;
    f.occupied = true;
    f.caller = caller;
    f.aggregate = reinterpret_cast<std::uintptr_t>(object);
    f.record = reinterpret_cast<std::uintptr_t>(record);
    f.context = context;
    if (!modifiersEnabled() || (context != 3 && context != 5)) return;
    bool knownCaller = true;
    if (context == 3 && caller == base + 0xdd1d85) f.guard = NativeGuardSite::ThrowCallerOne;
    else if (context == 3 && caller == base + 0xdd286f) f.guard = NativeGuardSite::ThrowCallerTwo;
    else if (context == 3 && caller == base + 0xdd2904) f.guard = NativeGuardSite::ThrowCallerThree;
    else if (context == 3 && caller == base + 0xdd3379) f.guard = NativeGuardSite::ThrowCallerFour;
    else if (context == 5 && caller == base + 0xd2c98a) { f.guard = NativeGuardSite::InjectorCaller; f.injector = true; }
    else knownCaller = false;
    const auto phase = currentPhase(base);
    if (!phase.isReadable || phase.phase != policy::WorldPhase::Night) return;
    const auto player = freshLocalPlayer(base);
    const auto aggregate = player ? freshInventoryAggregate(base, *player) : std::nullopt;
    if (!player || !aggregate || *aggregate != f.aggregate) return;
    const auto main = freshMainWallet(base, *player);
    const auto observedType = freshRecordItemType(base, f.record);
    if (!knownCaller) { recordNightRemoveTrace(base, caller, context, observedType ? *observedType : -1, 3u); return; }
    if (!main) { recordNightRemoveTrace(base, caller, context, observedType ? *observedType : -1, 4u); return; }
    f.player = *player;
    f.main = *main;
    f.phase = phase;
    f.valid = true;
    if (throwIdentity(f, base)) g_throwFrame = f;
    else recordNightRemoveTrace(base, caller, context, observedType ? *observedType : -1,
                                isFreshMainRecord(base, f.main, f.record) ? 7u : 4u);
  }
  ~ThrowScope() { g_throwFrame = saved; }
};
__declspec(noinline) bool __fastcall hookAggregateRemove(void* aggregate, void* record, std::int32_t context) {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope call;
  ThrowScope scope(aggregate, record, context, caller);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  const bool removed = original<MainRemove>(kAggregateIndex)(aggregate, record, context);
  if (removed) g_inventoryMutationEpoch.fetch_add(1, std::memory_order_relaxed);
  return removed;
}
__declspec(noinline) bool __fastcall hookMainRemove(void* mainObject, void* recordObject,
                                                    std::int32_t context) {
  const auto caller = DLE_RETURN_ADDRESS();
  CallScope scope;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  const auto frame = g_throwFrame;
  struct ChildScope {
    bool saved = g_throwFrame.childActive;
    ChildScope() { g_throwFrame.childActive = true; }
    ~ChildScope() { g_throwFrame.childActive = saved; }
  } child;
  if (caller == base + GameLayout::aggregateChildReturnRva && !frame.childActive &&
      (context == 3 || context == 5) && context == frame.context &&
      reinterpret_cast<std::uintptr_t>(mainObject) == frame.main &&
      reinterpret_cast<std::uintptr_t>(recordObject) == frame.record && throwIdentity(frame, base)) {
    const auto type = freshRecordItemType(base, frame.record);
    if (!type) {
      recordNightRemoveTrace(base, frame.caller, context, -1, 5u);
    } else {
      const bool allowed = frame.injector ? isNightInjectorType(*type) : isThrowableAmmoType(*type);
      if (allowed && throwIdentity(frame, base)) {
        if (frame.injector) {
          g_injectorNight.fetch_add(1, std::memory_order_relaxed);
          recordNightRemoveTrace(base, frame.caller, context, *type, 2u);
        } else {
          g_throwNight.fetch_add(1, std::memory_order_relaxed);
          recordNightRemoveTrace(base, frame.caller, context, *type, 1u);
        }
        return true; // Existing local record acknowledged; aggregate keeps its native loop/result.
      }
      recordNightRemoveTrace(base, frame.caller, context, *type, allowed ? 7u : 6u);
    }
  }
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  const bool removed = original<MainRemove>(4)(mainObject, recordObject, context);
  if (removed) g_inventoryMutationEpoch.fetch_add(1, std::memory_order_relaxed);
  return removed;
}
