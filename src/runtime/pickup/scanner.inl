// Clean 4-stage linear auto-pickup pipeline:
// Stage 1: Discover (FindObjectsInRadius + ActiveBox probe with 13m hysteresis)
// Stage 2: Resolve & Policy (single-pass batch header, cached playerPos, O(1) descriptor policy)
// Stage 3: Action Gate (native Query == 1/6 & Gate)
// Stage 4: Direct Dispatch & O(1) Receipt -> 6-state EntityRecord FSM.

bool equalsLower(const NativeString& value, const char* literal) noexcept {
  const auto length = std::strlen(literal);
  return value.count == length && (length == 0 || std::memcmp(value.bytes.data(), literal, length) == 0);
}
bool containsLower(const NativeString& value, const char* needle) noexcept {
  const auto length = std::strlen(needle);
  if (length == 0 || value.count < length) return false;
  for (std::uint32_t i = 0; i + length <= value.count; ++i)
    if (std::memcmp(value.bytes.data() + i, needle, length) == 0) return true;
  return false;
}
bool hasExcludedKeyword(const NativeString& value) noexcept {
  constexpr const char* excluded[] = {
    "challenge", "quest", "story", "bozak", "event", "test", "debug", "tutorial", "prologue", "mission"
  };
  for (const auto* token : excluded) if (containsLower(value, token)) return true;
  return false;
}
// Structural safety check for ordinary empty container / trash search (no brittle 8-sound / 10-pool whitelist).
bool ordinarySearchSound(std::uintptr_t root) noexcept {
  NativeString sound;
  return nativeString(root + 0x4a0, sound) && !hasExcludedKeyword(sound);
}
bool ordinarySearchLootType(std::uintptr_t root, std::uint32_t pool) noexcept {
  NativeString name;
  if (!nativeString(root + 0x518, name)) return false;
  if (pool == 0 && (name.count == 0 || equalsLower(name, "none"))) return false; // matches native 0x799910
  if (name.count == 0) return pool != 0;
  if (equalsLower(name, "none")) return false;
  if (equalsLower(name, "cont_trash") && pool == 0) return false;
  return !hasExcludedKeyword(name);
}

bool ordinaryEmptyCommon(std::uintptr_t root) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::uintptr_t descriptor = 0;
  std::uint32_t source = 0, itemNameLength = 0;
  std::uint8_t activeObject = 0, flags = 0;
  return readField(root, 0x3a8, descriptor) && !descriptor && vptrMatch(root + 0x3a0, base, 0x1563750) &&
         readField(root, 0x4d8, itemNameLength) && !itemNameLength &&
         readField(root, 0x498, flags) && !(flags & 2) &&
         readField(root, 0x240, source) && !source &&
         readField(root, 0x50, activeObject) && activeObject;
}
bool ordinaryTrashSearch(const TargetIdentity& target, const Lease& lease,
                         const std::array<float, 3>* cachedPlayerPos = nullptr,
                         bool skipFilter = false) noexcept {
  if (target.cls != &kClasses[2] || !ordinaryEmptyCommon(target.root)) return false;
  const auto root = target.root;
  std::uintptr_t userShared = 0, user = 0;
  std::uint32_t mode = 0, initialState = 0, otherSource = 0, pool = 0;
  if (!readField(root, 0x380, mode) || mode != 1 ||
      !readField(root, 0x494, initialState) || (initialState != 1 && initialState != 2) ||
      !readField(root, 0x4e8, otherSource) || otherSource != 0 || !readField(root, 0x510, pool) ||
      !readPair(root, 0x450, userShared, user)) return false;
  if ((userShared || user) && (user != lease.player || userShared != lease.player + 0x58)) return false;
  if (!ordinarySearchSound(root) || !ordinarySearchLootType(root, pool)) return false;
  return skipFilter || nativeTargetFilters(target, lease, cachedPlayerPos);
}
bool ordinaryEmptyBodySearch(const TargetIdentity& target, const Lease& lease,
                             const std::array<float, 3>* cachedPlayerPos = nullptr,
                             bool skipFilter = false) noexcept {
  std::uint8_t emptyFlag = 0;
  return target.cls == &kClasses[1] && ordinaryEmptyCommon(target.root) &&
         readField(target.root, 0x590, emptyFlag) && emptyFlag == 1 &&
         (skipFilter || nativeTargetFilters(target, lease, cachedPlayerPos));
}

enum class SearchResult { NotApplicable, Skipped, Requested };
void completeBoxOpen(EntityRecord& rec) noexcept {
  rec.state = EntityState::Tracked;
  rec.attempts = 0;
  rec.aux = 0;
  rec.setBoxState(1);
  g_boxesOpened.fetch_add(1, std::memory_order_relaxed);
}
bool confirmSearchState(const TargetIdentity& target, const Lease& lease, EntityRecord& rec) noexcept {
  std::int32_t state = 0;
  if (!rec.searching() || !isCurrentEntity(target, lease, false) ||
      !readField(target.root, 0x338, state) || state != 5) return false;
  rec.state = EntityState::Tracked;
  rec.setBoxState(5);
  forgetBox(rec);
  g_searchCompletions.fetch_add(1, std::memory_order_relaxed);
  return true;
}

enum class NativeActionStatus { GateRejected, Deferred, Dispatched };
struct NativeActionDispatch {
  NativeActionStatus status = NativeActionStatus::GateRejected;
  std::uint32_t query = 0xffffffffu;
  int gate = -1;
  bool flightHealthy = false;
};

template <class PostGateGuard, class PrepareRecord>
NativeActionDispatch dispatchNativeAction(const TargetIdentity& target, const TargetClass& cls,
                                          std::uintptr_t objectRoot, std::uint32_t expectedAction,
                                          const void* context, const Lease& lease, EntityRecord& rec,
                                          std::atomic<std::uint64_t>& requestCounter,
                                          PostGateGuard&& postGateGuard,
                                          PrepareRecord&& prepareRecord) noexcept {
  NativeActionDispatch result{};
  auto* object = reinterpret_cast<void*>(objectRoot);
  result.query = gameFunction<QueryAction>(cls.query)(object, context);
  if (result.query != expectedAction) return result;
  result.gate = gameFunction<GateAction>(cls.gate)(object, expectedAction, context) ? 1 : 0;
  if (result.gate != 1 || pausePending(lease) || !postGateGuard()) return result;
  if (deferDispatch()) {
    result.status = NativeActionStatus::Deferred;
    return result;
  }
  prepareRecord();
  rec.setFlag(rec_flag::kInFlight, true);
  const auto epoch = g_historyEpoch;
  requestCounter.fetch_add(1, std::memory_order_relaxed);
  dispatchConsumer(lease.player, objectRoot, context);
  result.status = NativeActionStatus::Dispatched;
  result.flightHealthy = finishFlight(rec, target, epoch, true);
  return result;
}

bool openOrdinaryBox(const TargetIdentity& target, const void* context, const Lease& lease,
                     EntityRecord& rec, const std::array<float, 3>& playerPos) noexcept {
  const auto now32 = static_cast<std::uint32_t>(GetTickCount64());
  if (rec.inFlight() || rec.quarantined() || rec.attempts >= kMaximumAttempts ||
      (rec.state == EntityState::Opening && now32 - rec.aux < 200u) ||
      !ordinaryClosedBox(target, lease, &playerPos, true)) {
    traceSelectedPickup("box_unavailable", target, lease);
    return false;
  }
  const auto dispatched = dispatchNativeAction(
      target, *target.cls, target.root, 6u, context, lease, rec, g_boxOpenRequests,
      [&]() noexcept { return ordinaryClosedBox(target, lease, &playerPos, false); },
      [&]() noexcept {
        rec.state = EntityState::Opening;
        ++rec.attempts;
        rec.aux = now32;
      });
  if (dispatched.status == NativeActionStatus::GateRejected) {
    traceSelectedPickup("box_open_gate", target, lease, dispatched.query, dispatched.gate);
    g_boxOpenSkips.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  if (dispatched.status == NativeActionStatus::Deferred) return false;
  bool opened = false;
  if (dispatched.flightHealthy) {
    std::int32_t state = 0;
    if (pickup_identity::attached(rec.observer, target.root) &&
        readField(target.root, 0x338, state) && state == 1) {
      completeBoxOpen(rec);
      opened = true;
    }
  }
  traceSelectedPickup(opened ? "box_opened" : "box_open_requested",
                      target, lease, dispatched.query, dispatched.gate);
  return true;
}

SearchResult dispatchEmptySearch(const TargetIdentity& target, const void* context, const Lease& lease,
                                 EntityRecord& rec, const std::array<float, 3>& playerPos, bool emptyBody) noexcept {
  const bool applicable = emptyBody ? ordinaryEmptyBodySearch(target, lease, &playerPos, true)
                                    : ordinaryTrashSearch(target, lease, &playerPos, true);
  if (!applicable) return SearchResult::NotApplicable;
  if (rec.searching() || rec.inFlight() || rec.quarantined() || rec.done()) {
    traceSelectedPickup(emptyBody ? "empty_body_already_handled" : "search_already_handled", target, lease);
    return SearchResult::Skipped;
  }
  const auto dispatched = dispatchNativeAction(
      target, interactionClass(target), interactionRoot(target), 1u, context, lease, rec, g_searchRequests,
      [&]() noexcept {
        // Post-gate guard catches mid-gate reward/delegate/entity mutation (e.g., scripted swap).
        return ordinaryContainerRewardSafe(target.root) && isCurrentEntity(target, lease, true) &&
               sameZombieBody(target, lease);
      },
      [&]() noexcept { rec.state = EntityState::Searching; });
  if (dispatched.status == NativeActionStatus::GateRejected) {
    g_searchGateSkips.fetch_add(1, std::memory_order_relaxed);
    traceSelectedPickup(emptyBody ? "empty_body_gate" : "search_gate",
                        target, lease, dispatched.query, dispatched.gate);
    return SearchResult::Skipped;
  }
  if (dispatched.status == NativeActionStatus::Deferred) return SearchResult::Skipped;
  const bool searched = dispatched.flightHealthy && confirmSearchState(target, lease, rec);
  traceSelectedPickup(emptyBody ? (searched ? "empty_body_completed" : "empty_body_requested")
                                : (searched ? "search_completed" : "search_requested"),
                      target, lease, dispatched.query, dispatched.gate);
  return SearchResult::Requested;
}

CandidateRef candidateRef(std::uintptr_t root, std::uint8_t clsTag = 0) noexcept {
  CandidateRef ref;
  if (root && readField(root, 0x48, ref.owner) && ref.owner && readField(ref.owner, 0x50, ref.id)) {
    ref.root = root;
    ref.classTag = clsTag;
  }
  return ref;
}

std::array<CandidateRef, kScanCapacity> g_rangeSnapshot{};
std::array<CandidateRef, 512> g_boxSnapshot{};

void updateMaximum(std::atomic<std::uint64_t>& maximum, std::uint64_t value) noexcept {
  auto old = maximum.load(std::memory_order_relaxed);
  while (old < value && !maximum.compare_exchange_weak(old, value, std::memory_order_relaxed)) {}
}

struct PickupWork {
  PickupClock::time_point start;
  std::array<float, 3> playerPos{};
  WalletSummary wallet{};
  std::uint32_t scanId = 1;
  std::uint32_t receipts = 0, opens = 0, searches = 0;
  std::uint64_t firstOpenUs = 0, firstReadyUs = 0, firstReceiptUs = 0, lastReceiptUs = 0;
  bool yielded = false, sawChild = false, walletValid = false, hasMoreWork = false;

  std::uint64_t elapsedUs() const noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(PickupClock::now() - start).count();
  }
  bool currentWallet(const Lease& lease, WalletSummary& out) noexcept {
    if (!walletValid) walletValid = readWalletSummary(lease, wallet);
    if (!walletValid) return false;
    out = wallet;
    return true;
  }
  bool outOfTime() noexcept {
    if (!(g_dispatch && g_dispatch->deferred) && PickupClock::now() - start < kPickupDispatchWindow) return false;
    if (g_dispatch) g_dispatch->deferred = true;
    yielded = true;
    return true;
  }
  void opened() noexcept { if (opens++ == 0) firstOpenUs = elapsedUs(); }
  void childReady() noexcept { if (!sawChild) { sawChild = true; firstReadyUs = elapsedUs(); } }
  void received() noexcept {
    lastReceiptUs = elapsedUs();
    if (receipts++ == 0) firstReceiptUs = lastReceiptUs;
  }
  ~PickupWork() {
    const auto spent = elapsedUs();
    updateMaximum(g_maxWorkUs, spent);
    updateMaximum(g_maxUpdateReceipts, receipts);
    if (spent > pickupWorkBudgetUs) g_overBudgetUpdates.fetch_add(1, std::memory_order_relaxed);
    if (yielded || (g_dispatch && g_dispatch->deferred)) g_timeDeferrals.fetch_add(1, std::memory_order_relaxed);
    g_budget.pendingWork = yielded || hasMoreWork || opens > 0 || searches > 0;
  }
};

enum class Step { Done, NextPayload, Children };
bool isUnusedProbe(const EntityRecord& rec) noexcept {
  return rec.occupied() && !rec.inFlight() && rec.state == EntityState::Tracked &&
         !rec.activeBoxToken && !rec.attempts && !rec.stampOrPayload && !rec.aux;
}
void releaseUnusedProbe(EntityRecord& rec) noexcept {
  if (isUnusedProbe(rec)) clearHistorySlot(rec, true);
}
Step skipFiltered(const char* reason, const TargetIdentity& target, const Lease& lease,
                  std::atomic<std::uint64_t>& detail, bool countFilter = true) noexcept {
  traceSelectedPickup(reason, target, lease);
  detail.fetch_add(1, std::memory_order_relaxed);
  if (countFilter) g_filter.fetch_add(1, std::memory_order_relaxed);
  return Step::Done;
}
struct TargetProbe {
  EntityRecord* entry = nullptr;
  std::uintptr_t root = 0;
  std::uint64_t epoch = 0;
  std::int32_t localId = 0;
  ~TargetProbe() {
    if (!entry || epoch != g_historyEpoch || entry->root != root || entry->localId != localId ||
        !isUnusedProbe(*entry)) return;
    releaseUnusedProbe(*entry);
  }
};

bool knownFinished(const CandidateRef& ref, const Lease& lease, std::uint32_t scanId) noexcept {
  if (!ref.root) return true;
  TargetIdentity key;
  key.root = ref.root;
  key.localId = ref.id;
  const auto* rec = targetHistory(key, lease, false);
  if (!rec) return false;
  if (rec->done() && rec->singleReceipt()) {
    g_duplicates.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
  return rec->complexBox() && rec->aux != 0 && rec->aux == scanId;
}

bool resolveCorpseTarget(std::uintptr_t base, TargetIdentity& target, const Lease& lease) noexcept {
  if (target.cls == &kClasses[3]) {
    std::uintptr_t shared = 0, body = 0;
    if (!readPair(target.root, 0x1768, shared, body)) { g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false; }
    if (shared || body) {
      std::int32_t bodyState = -1;
      std::uint32_t directCount = 0;
      const bool bodyReady = body && readField(body, 0x338, bodyState) && bodyState == 1;
      const bool hasDirect = readField(target.root, 0x678, directCount) && directCount > 0;
      if (bodyReady || !hasDirect) {
        if (!captureZombieBody(target, lease, target.root, body)) {
          traceSelectedPickup("zombie_link", target, lease);
          g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false;
        }
        return true;
      }
      if (!ordinaryDeadHuman(base, target.root)) {
        traceSelectedPickup("human_state_or_module", target, lease);
        g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false;
      }
      return true;
    }
    if (!ordinaryDeadHuman(base, target.root)) {
      traceSelectedPickup("human_state_or_module", target, lease);
      g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false;
    }
    if (!readPair(target.root, 0x700, shared, body)) { g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false; }
    if (shared || body) {
      if (!body || shared != body + 0x58 || !targetClass(base, body, kClasses[1])) {
        g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false;
      }
      target.root = body; target.cls = &kClasses[1];
      if (!entityLocalId(target.root, target.localId)) { g_classSkips.fetch_add(1, std::memory_order_relaxed); return false; }
    }
    return true;
  }
  if (target.cls == &kClasses[1] && !target.zombie.root) {
    std::uintptr_t shared = 0, human = 0;
    if (!readPair(target.root, 0x560, shared, human)) { g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false; }
    if ((shared || human) && !captureZombieBody(target, lease, human, target.root)) {
      traceSelectedPickup("body_owner_link", target, lease);
      g_stateSkips.fetch_add(1, std::memory_order_relaxed); return false;
    }
  }
  return true;
}

bool resolveNonCorpseState(TargetIdentity& target, const pickup_identity::Snapshot* verifiedParent,
                           const Lease& lease, PickupWork& work, std::int32_t& boxStateOut) noexcept {
  if (target.cls == &kClasses[kContainerItemIndex]) {
    if (!boxItemParent(target, lease, target.boxParent, verifiedParent)) {
      skipFiltered("box_child_not_available", target, lease, g_stateSkips, false);
      return false;
    }
    if (verifiedParent && (target.boxParent.root != verifiedParent->root ||
                           target.boxParent.id != verifiedParent->id ||
                           target.boxParent.owner != verifiedParent->owner)) return false;
    work.childReady();
    return true;
  }
  if (isItemSpawnerClass(target.cls) && !ordinaryItemSpawner(target)) {
    std::uint8_t taken = 0;
    if (readField(target.root, 0x47d, taken) && taken != 0) {
      if (auto* existing = targetHistory(target, lease, false);
          existing && existing->done() && !existing->singleReceipt())
        existing->setFlag(rec_flag::kSpawnerObservedTaken, true);
    }
    skipFiltered("spawner_not_available", target, lease, g_stateSkips);
    return false;
  }
  if (target.cls == &kClasses[kCollectableObjectIndex] && !ordinaryCollectableObject(target)) {
    skipFiltered("collectable_not_available", target, lease, g_stateSkips);
    return false;
  }
  if (target.cls != &kClasses[1] && target.cls != &kClasses[2] && !isComplexBoxClass(target.cls)) return true;
  if (!readField(target.root, 0x338, boxStateOut)) {
    g_stateSkips.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  if (boxStateOut == 1 || (target.cls != &kClasses[1] && boxStateOut == 2)) return true;
  if (auto* existing = targetHistory(target, lease, false)) {
    existing->setBoxState(boxStateOut);
    forgetBox(*existing);
    if (existing->state == EntityState::Opening) {
      existing->state = EntityState::Tracked;
      existing->attempts = 0;
      existing->aux = 0;
    }
    if (boxStateOut == 5 && (target.cls == &kClasses[1] || target.cls == &kClasses[2]) && existing->searching()) {
      target.observer = &existing->observer;
      if (confirmSearchState(target, lease, *existing))
        traceSelectedPickup("search_completed_later", target, lease);
      return false;
    }
  }
  g_stateSkips.fetch_add(1, std::memory_order_relaxed);
  g_filter.fetch_add(1, std::memory_order_relaxed);
  return false;
}

enum class ContainerStep { ContinueToLoot, Done, Children };
ContainerStep handleContainerStage(const CandidateRef& ref, const TargetIdentity& target,
                                   const void* nativeContext, const Lease& lease, PickupWork& work,
                                   EntityRecord& history, std::int32_t boxState, bool capturedEntity,
                                   pickup_identity::Snapshot& targetSnap, TargetProbe& probe,
                                   EntityRecord*& boxHistory, pickup_identity::Snapshot& boxSnapOut) noexcept {
  std::int32_t state = boxState;
  if (state == 1 && history.state == EntityState::Opening) {
    completeBoxOpen(history);
  } else {
    history.setBoxState(state);
  }
  if (state == 2) {
    const auto epoch = g_historyEpoch;
    if (!openOrdinaryBox(target, nativeContext, lease, history, work.playerPos)) {
      if (history.activeBoxToken && !targetWithinRadius(target, lease, &work.playerPos, kBoxReleaseRadiusSq))
        forgetBox(history);
      return ContainerStep::Done;
    }
    work.opened();
    if (epoch != g_historyEpoch || !history.occupied() || history.localId != ref.id ||
        !pickup_identity::attached(history.observer, ref.root)) return ContainerStep::Done;
    rememberBox(history, ref, isComplexBoxClass(target.cls));
    if (!readField(target.root, 0x338, state) || state != 1) return ContainerStep::Done;
    if (history.state == EntityState::Opening) completeBoxOpen(history);
    else history.setBoxState(state);
    if (target.cls == &kClasses[2] && work.outOfTime()) return ContainerStep::Done;
  }
  if (!isComplexBoxClass(target.cls)) return ContainerStep::ContinueToLoot;
  if (state != 1 || !boxNotOccupied(target.root, lease)) {
    forgetBox(history);
    return ContainerStep::Done;
  }
  if (!capturedEntity) {
    if (!pickup_identity::capture(g_engine.load(), target.root, lease.level, targetSnap) ||
        targetSnap.id != target.localId) {
      forgetBox(history);
      return ContainerStep::Done;
    }
    if (!targetWithinRadius(target, lease, &work.playerPos)) {
      if (!targetWithinRadius(target, lease, &work.playerPos, kBoxReleaseRadiusSq)) forgetBox(history);
      return ContainerStep::Done;
    }
  }
  if (history.aux == work.scanId) return ContainerStep::Done;
  history.aux = work.scanId;
  rememberBox(history, ref, true);
  probe.entry = nullptr;
  boxHistory = &history;
  boxSnapOut = targetSnap;
  return ContainerStep::Children;
}

Step dispatchLootStage(TargetIdentity& target, const void* nativeContext, const Lease& lease,
                       PickupWork& work, EntityRecord& history, const TargetPayload& payload) noexcept {
  target.lootId = target.cls == &kClasses[3] ? 0u : payload.root.descriptor.id;
  if (history.blocked()) {
    WalletSummary sum{};
    if (work.currentWallet(lease, sum) && isBlockedUnchanged(history, lease, sum, &payload)) {
      forgetBox(history);
      return skipFiltered("capacity_blocked", target, lease, g_capacitySkips, false);
    }
    clearBlocked(history);
  }
  if (payload.root.descriptor.category == 6 && collectableAlreadyOwned(lease, payload.root.descriptor.id)) {
    forgetBox(history);
    return skipFiltered("collectable_owned", target, lease, g_duplicates, false);
  }
  if (history.quarantined() || history.inFlight() || history.attempts >= kMaximumAttempts) {
    forgetBox(history);
    return skipFiltered("receipt_quarantine_or_retry", target, lease, g_retrySkips, false);
  }
  if (history.done() && payload.humanRoot &&
      (history.stampOrPayload != payload.root.address || payload.humanCount < history.aux)) {
    history.state = EntityState::Tracked;
  }
  if (history.done() && isItemSpawnerClass(target.cls) && !history.singleReceipt() &&
      history.spawnerObservedTaken() && spawnerRespawns(target.root)) {
    history.state = EntityState::Tracked;
    history.setFlag(rec_flag::kSpawnerObservedTaken, false);
  }
  if (history.done()) {
    forgetBox(history);
    return skipFiltered("already_received", target, lease, g_duplicates, false);
  }

  const auto& icls = interactionClass(target);
  auto* const iobj = reinterpret_cast<void*>(interactionRoot(target));
  const auto action = gameFunction<QueryAction>(icls.query)(iobj, nativeContext);
  if (action != 1) {
    forgetBox(history);
    traceSelectedPickup("native_query", target, lease, action);
    g_actionSkips.fetch_add(1, std::memory_order_relaxed);
    g_filter.fetch_add(1, std::memory_order_relaxed);
    return Step::Done;
  }
  const int gate = gameFunction<GateAction>(icls.gate)(iobj, 1u, nativeContext) ? 1 : 0;
  if (gate != 1) {
    traceSelectedPickup("native_gate", target, lease, action, gate);
    g_actionSkips.fetch_add(1, std::memory_order_relaxed);
    g_filter.fetch_add(1, std::memory_order_relaxed);
    return Step::Done;
  }
  if (work.outOfTime()) return Step::Done;

  const auto epoch = g_historyEpoch;
  WalletSummary beforeWallet{}, afterWallet{};
  const bool haveBefore = work.currentWallet(lease, beforeWallet);
  const auto outcome = submitTracked(target, nativeContext, lease, payload, &history,
                                     haveBefore ? &beforeWallet : nullptr, &afterWallet, true);
  if (outcome.status != ReceiptStatus::NotSubmitted && afterWallet.stamp != 0) {
    work.wallet = afterWallet;
    work.walletValid = true;
  }
  if (outcome) work.received();
  const bool sameHistory = epoch == g_historyEpoch && history.occupied() &&
                           history.root == target.root && history.localId == target.localId;
  const auto reason = outcome ? "confirmed"
                    : outcome.status == ReceiptStatus::Blocked ? "capacity_blocked"
                    : outcome.status == ReceiptStatus::SubmittedUnknown ? "submitted_unconfirmed"
                    : "not_submitted";
  traceSelectedPickup(reason, target, lease, action, -1);
  if (outcome) {
    g_success.fetch_add(1, std::memory_order_relaxed);
    if (sameHistory) {
      forgetBox(history);
      if (payload.humanRoot && !history.done()) { work.hasMoreWork = true; return Step::NextPayload; }
    }
  } else if (outcome.status == ReceiptStatus::Blocked) {
    g_capacitySkips.fetch_add(1, std::memory_order_relaxed);
    if (sameHistory) forgetBox(history);
  } else if (outcome.status == ReceiptStatus::SubmittedUnknown) {
    g_lastUnconfirmedId.store(payload.root.descriptor.id, std::memory_order_relaxed);
    g_unconfirmed.fetch_add(1, std::memory_order_relaxed);
    if (sameHistory) forgetBox(history);
  }
  return Step::Done;
}

Step processCandidate(const CandidateRef& ref, const pickup_identity::Snapshot* verifiedParent,
                      const Lease& lease, const void* nativeContext, PickupWork& work,
                      EntityRecord*& boxHistory, pickup_identity::Snapshot& boxSnapOut) noexcept {
  if (!ref.root) return Step::Done;
  const auto current = candidateRef(ref.root, ref.classTag);
  if (!current.root || current.owner != ref.owner || current.id != ref.id) return Step::Done;
  const auto base = g_base.load(std::memory_order_acquire);
  TargetIdentity target{ref.root, nullptr, ref.id};

  // Stage 2a: Single batch-read class classification
  const auto classIndex = classifyTarget(base, target.root);
  if (classIndex >= std::size(kClasses)) return skipFiltered("class_or_local_id", target, lease, g_classSkips);
  target.cls = &kClasses[classIndex];
  g_recognized[classIndex].fetch_add(1, std::memory_order_relaxed);

  // Stage 2b: Resolve linked corpse / box-child / spawner / collectable / container state
  std::int32_t boxState = -1;
  if (!resolveCorpseTarget(base, target, lease) ||
      !resolveNonCorpseState(target, verifiedParent, lease, work, boxState)) return Step::Done;
  if (target.root == ref.root) target.nativeOwner = ref.owner;

  const bool container = target.cls == &kClasses[2] || isComplexBoxClass(target.cls);
  const bool pureItem = target.cls == &kClasses[0] || target.cls == &kClasses[kContainerItemIndex] ||
                        isItemSpawnerClass(target.cls) || target.cls == &kClasses[kCollectableObjectIndex];

  // Stage 2c: Lookup or attach EntityRecord (single O(1) identity capture)
  auto* history = targetHistory(target, lease, false);
  if (history && history->done() && history->singleReceipt())
    return skipFiltered("already_received", target, lease, g_duplicates, false);
  if (history && history->blocked() && !history->blockedStackable()) {
    WalletSummary sum{};
    if (work.currentWallet(lease, sum) && isBlockedUnchanged(*history, lease, sum))
      return skipFiltered("capacity_blocked", target, lease, g_capacitySkips, false);
  }

  TargetPayload payload;
  bool hasPayload = false, capturedEntity = false;
  pickup_identity::Snapshot targetSnap{};
  if (!history) {
    if (!boxNotOccupied(target.root, lease) ||
        (target.zombie.root && !boxNotOccupied(target.zombie.root, lease)) ||
        !pickup_identity::capture(g_engine.load(), target.root, lease.level, targetSnap) ||
        targetSnap.id != target.localId ||
        (target.nativeOwner && target.nativeOwner != targetSnap.owner))
      return skipFiltered("state_owner_or_distance", target, lease, g_stateSkips);
    capturedEntity = true;
    if (!targetWithinRadius(target, lease, &work.playerPos))
      return skipFiltered("state_owner_or_distance", target, lease, g_stateSkips);
    if (pureItem) {
      if (!readTargetPayload(target, payload))
        return skipFiltered("payload_or_policy", target, lease, g_payloadSkips);
      hasPayload = true;
    }
    history = targetHistory(target, lease, true, true);
  }
  if (!history) {
    if (g_historyCount >= kMaximumObjects)
      return skipFiltered("identity_or_history", target, lease, g_retrySkips, false);
    if (!container && target.cls != &kClasses[kContainerItemIndex])
      return skipFiltered("state_owner_or_distance", target, lease, g_stateSkips);
    return Step::Done;
  }
  TargetProbe probe{history, target.root, g_historyEpoch, target.localId};
  target.observer = &history->observer;
  if (deferDispatch()) return Step::Done;

  // Stage 2d/3a: Container opening & ComplexContainer child delegation
  if (container) {
    const auto cstep = handleContainerStage(ref, target, nativeContext, lease, work, *history,
                                            boxState, capturedEntity, targetSnap, probe, boxHistory, boxSnapOut);
    if (cstep == ContainerStep::Done) return Step::Done;
    if (cstep == ContainerStep::Children) return Step::Children;
  }

  // Stage 2e: Filter & distance check (skip redundant entity/radius if just verified)
  if (!nativeTargetFilters(target, lease, &work.playerPos, verifiedParent, capturedEntity, capturedEntity)) {
    if ((history->activeBoxToken || history->blocked()) &&
        !targetWithinRadius(target, lease, &work.playerPos, kBoxReleaseRadiusSq)) {
      forgetBox(*history);
      if (history->blocked()) clearBlocked(*history);
    }
    return skipFiltered("state_owner_or_distance", target, lease, g_stateSkips);
  }

  // Stage 2f: Read payload & policy (or handle empty trash/body search)
  if (!hasPayload && !readTargetPayload(target, payload)) {
    auto search = dispatchEmptySearch(target, nativeContext, lease, *history, work.playerPos, false);
    if (search == SearchResult::NotApplicable)
      search = dispatchEmptySearch(target, nativeContext, lease, *history, work.playerPos, true);
    if (search == SearchResult::Requested) { ++work.searches; return Step::Done; }
    if (search == SearchResult::Skipped) return Step::Done;
    forgetBox(*history);
    return skipFiltered("payload_or_policy", target, lease, g_payloadSkips);
  }

  // Stage 3 & 4: Action Gate, Direct Dispatch & O(1) Receipt
  return dispatchLootStage(target, nativeContext, lease, work, *history, payload);
}

std::uint64_t hashBoxChildFlags(std::uintptr_t shared, std::uintptr_t child, std::uint64_t hash) noexcept {
  std::uint8_t taken = 1, visible = 0, enabled = 0;
  std::uint64_t bits = 0;
  if (child && shared == child + 0x58 &&
      readField(child, 0x400, taken) && readField(child, 0x1a8, visible) && readField(child, 0x1b0, enabled)) {
    bits = ((taken & 1u) ? 1ull : 0ull) | (visible ? 2ull : 0ull) | (enabled ? 4ull : 0ull) | 8ull;
  }
  return (hash ^ bits) * 1099511628211ull;
}

bool scanBoxChildren(std::uintptr_t boxRoot, bool fillSnapshot, std::uint32_t& countOut,
                     std::uintptr_t& tailOut, std::uint64_t& hashOut) noexcept {
  std::uint32_t count = 0;
  std::uintptr_t tail = 0;
  std::uint64_t hash = 1469598103934665603ull;
  if (!walkBoxChildren(boxRoot, static_cast<std::uint32_t>(g_boxSnapshot.size()),
        [&](std::uint32_t i, std::uintptr_t shared, std::uintptr_t child) noexcept {
          if (fillSnapshot) {
            g_boxSnapshot[i] = child && shared == child + 0x58
                ? candidateRef(child, static_cast<std::uint8_t>(kContainerItemIndex + 1)) : CandidateRef{};
          }
          hash = hashBoxChildFlags(shared, child, hash);
          return true;
        }, &count, &tail)) return false;
  countOut = count; tailOut = tail; hashOut = hash;
  return true;
}
std::uint32_t snapshotBox(const CandidateRef& box, std::uintptr_t& observedTail,
                          std::uint64_t& observedFlags) noexcept {
  std::uint32_t count = 0;
  return scanBoxChildren(box.root, true, count, observedTail, observedFlags) ? count : 0u;
}
void refreshActiveBoxFlags(ActiveBox& box) noexcept {
  std::uint32_t count = 0;
  std::uintptr_t tail = 0;
  std::uint64_t hash = 0;
  if (scanBoxChildren(box.ref.root, false, count, tail, hash)) {
    box.lastChildCount = static_cast<std::uint16_t>(count);
    box.lastChildTail = tail;
    box.lastChildFlags = hash;
  }
}

void collectCandidate(const CandidateRef& ref, const Lease& lease, const void* context,
                      PickupWork& work) noexcept {
  if (knownFinished(ref, lease, work.scanId)) return;
  EntityRecord* history = nullptr;
  pickup_identity::Snapshot parentSnap{};
  for (;;) {
    if (pausePending(lease)) return;
    const auto step = processCandidate(ref, nullptr, lease, context, work, history, parentSnap);
    if (step == Step::Done) return;
    if (step == Step::NextPayload) {
      if (work.outOfTime()) return;
      continue;
    }
    auto* activeBox = findActiveBox(*history);
    std::uintptr_t observedTail = 0;
    std::uint64_t observedFlags = 0;
    const auto children = snapshotBox(ref, observedTail, observedFlags);
    if (activeBox) {
      activeBox->lastChildCount = static_cast<std::uint16_t>(children);
      activeBox->lastChildTail = observedTail;
      activeBox->lastChildFlags = observedFlags;
    }
    if (!children) return;
    const auto start = history->nextChild % children;
    const auto receiptsBefore = work.receipts;
    const auto refreshIfChanged = [&]() noexcept {
      if (work.receipts != receiptsBefore && activeBox && pickup_identity::attached(history->observer, ref.root))
        refreshActiveBoxFlags(*activeBox);
    };
    for (std::uint32_t i = 0; i < children; ++i) {
      const auto index = (start + i) % children;
      if (knownFinished(g_boxSnapshot[index], lease, work.scanId)) continue;
      if (work.outOfTime()) {
        history->nextChild = static_cast<std::uint16_t>(index);
        g_budget.resumeBoxSlot = static_cast<std::uint16_t>(history - g_history.data());
        g_budget.resumeBoxToken = history->activeBoxToken;
        refreshIfChanged();
        return;
      }
      if (pausePending(lease) || !pickup_identity::attached(history->observer, ref.root)) return;
      history->nextChild = static_cast<std::uint16_t>((index + 1) % children);
      EntityRecord* unused = nullptr;
      pickup_identity::Snapshot unusedSnap{};
      processCandidate(g_boxSnapshot[index], &parentSnap, lease, context, work, unused, unusedSnap);
    }
    refreshIfChanged();
    return;
  }
}

bool boxChanged(const ActiveBox& box) noexcept {
  const auto& rec = g_history[box.historySlot];
  if (rec.activeBoxToken != box.token || !pickup_identity::attached(rec.observer, box.ref.root)) return false;
  std::int32_t state = 0;
  if (!readField(box.ref.root, 0x338, state)) return false;
  if (rec.boxStateDiffers(state)) return true;
  if (!box.complex || state != 1) return false;
  std::array<std::uint8_t, 0x14> hdr{};
  if (!pickup_reads::readBlock(box.ref.root + 0x4a0, hdr)) return false;
  const auto tail = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x08);
  const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x10);
  if (count != box.lastChildCount || tail != box.lastChildTail) return true;
  if (count == 0 || count > g_boxSnapshot.size()) return false;
  std::uint32_t walked = 0;
  std::uintptr_t walkedTail = 0;
  std::uint64_t hash = 0;
  return scanBoxChildren(box.ref.root, false, walked, walkedTail, hash) && hash != box.lastChildFlags;
}

__declspec(noinline) bool autoLoot(const void* nativeContext, const Lease& lease,
                                   const std::array<float, 3>* preReadPos) noexcept {
  if (!g_enumerationBound.load(std::memory_order_acquire) || !g_payloadBound.load(std::memory_order_acquire) ||
      !g_receiptBound.load(std::memory_order_acquire) || !nativeContextGate(nativeContext, lease)) return false;
  PickupWork work{g_budget.started};
  synchronizeHistory(lease);
  reclaimHistory(lease);

  std::array<float, 3> center{};
  if (preReadPos) {
    center = *preReadPos;
  } else {
    if (!readPlayerPositionRaw(lease.player, center)) {
      g_positionSkips.fetch_add(1, std::memory_order_relaxed);
      g_stale.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    if (checkTeleportReset(center, &work.hasMoreWork)) return false;
  }
  work.playerPos = center;
  g_budget.lastPosition = center;
  g_budget.hasPosition = true;

  // Stage 1: Radius discovery
  VectorScope candidates(g_engineFree);
  const auto engine = g_engine.load(std::memory_order_acquire);
  const bool found = reinterpret_cast<NativeFindRadius>(engine + addresses::engine::kFindRadiusRva)(
      reinterpret_cast<void*>(lease.level), &candidates.vector, center.data(), kRadius, nullptr, false, nullptr);
  const auto rawScan = static_cast<std::uint32_t>(g_scans.fetch_add(1, std::memory_order_relaxed) + 1);
  work.scanId = rawScan ? rawScan : 1u;
  const auto now = GetTickCount64();
  if (g_budget.lastScan && now >= g_budget.lastScan) {
    const auto interval = now - g_budget.lastScan;
    g_scanIntervalLastMs.store(interval, std::memory_order_relaxed);
    updateMaximum(g_scanIntervalMaxMs, interval);
  }
  g_budget.lastScan = now;
  if (!validateLease(lease)) {
    g_enumerationSkips.fetch_add(1, std::memory_order_relaxed);
    g_stale.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
  const bool usableList = found && candidates.valid();
  if (!usableList) g_enumerationSkips.fetch_add(1, std::memory_order_relaxed);
  if (work.outOfTime()) return true;

  pruneActiveBoxes();
  const auto inRange = usableList ? candidates.vector.count : 0u;
  const auto pending = static_cast<std::uint32_t>(g_activeBoxCount);
  const auto total = inRange + pending;
  if (!total) { g_budget.roundRobin = 0; return true; }

  const auto base = g_base.load(std::memory_order_acquire);
  const auto start = g_budget.roundRobin % total;
  std::uint32_t captured = 0;
  for (; captured < total && captured < g_rangeSnapshot.size(); ++captured) {
    if (captured && PickupClock::now() - work.start >= kPickupDispatchWindow / 2) break;
    const auto index = (start + captured) % total;
    if (index >= inRange) {
      g_rangeSnapshot[captured] = g_activeBoxes[index - inRange].ref;
      continue;
    }
    std::uintptr_t control = 0;
    if (readField(candidates.vector.buffer, index * sizeof(control), control) && control >= 0x18) {
      const auto clsIdx = matchPrimaryClassIndex(base, control - 0x18);
      if (clsIdx < std::size(kClasses)) {
        g_rangeSnapshot[captured] = candidateRef(control - 0x18, static_cast<std::uint8_t>(clsIdx + 1));
      } else {
        g_rangeSnapshot[captured] = CandidateRef{0, 0, 0, 0xff};
      }
    } else {
      g_rangeSnapshot[captured] = CandidateRef{};
    }
  }

  // Resume interrupted box children first
  if (g_budget.resumeBoxToken && !work.outOfTime()) {
    const auto& rec = g_history[g_budget.resumeBoxSlot];
    const auto token = g_budget.resumeBoxToken;
    g_budget.resumeBoxToken = 0;
    if (rec.activeBoxToken == token && pickup_identity::attached(rec.observer, rec.root))
      collectCandidate(candidateRef(rec.root), lease, nativeContext, work);
  }
  // Probe newly opened / changed active boxes immediately
  for (std::uint32_t i = 0; i < pending; ++i) {
    if (pausePending(lease) || PickupClock::now() - work.start >= kPickupDispatchWindow / 2) break;
    const auto index = g_budget.nextBoxProbe % pending;
    g_budget.nextBoxProbe = (index + 1) % pending;
    const auto& box = g_activeBoxes[index];
    if (boxChanged(box)) collectCandidate(box.ref, lease, nativeContext, work);
  }
  // Main single-pass drain over snapshot
  std::uint32_t visited = 0;
  for (; visited < captured; ++visited) {
    if (work.outOfTime() || pausePending(lease)) break;
    g_candidates.fetch_add(1, std::memory_order_relaxed);
    const auto& slot = g_rangeSnapshot[visited];
    if (slot.nonLoot()) {
      g_classSkips.fetch_add(1, std::memory_order_relaxed);
      g_filter.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    collectCandidate(slot, lease, nativeContext, work);
  }
  if (visited < total && !pausePending(lease)) work.yielded = true;
  g_budget.roundRobin = total ? (start + visited) % total : 0u;
  return true;
}
