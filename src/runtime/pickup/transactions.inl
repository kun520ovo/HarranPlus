// 64B cache-line-aligned EntityRecord FSM, 128-slot ActiveBox table, O(1) WalletSummary,
// and direct-dispatch receipt confirmation (replaces full-backpack readInventoryFingerprint).
struct CandidateRef {
  std::uintptr_t root = 0, owner = 0;
  std::int32_t id = 0;
  std::uint8_t classTag = 0; // 0 = unknown, 1..10 = kClasses[tag - 1], 0xff = nonLoot (all-zero keeps arrays in .bss)
  bool nonLoot() const noexcept { return classTag == 0xff; }
};

enum class EntityState : std::uint8_t {
  Tracked = 0,   // Observer attached, eligible for pickup/open/search
  Opening,       // Closed box Open6 dispatched; awaiting state 2 -> 1
  Searching,     // Empty container/body search dispatched; awaiting state -> 5
  Blocked,       // Native refusal / bag full; backs off until wallet/epoch/stack change or TTL
  Done,          // Receipt confirmed
  Quarantined    // Unconfirmed mid-call session loss or excessive pre-submit faults
};

namespace rec_flag {
inline constexpr std::uint8_t kOccupied             = 1u << 0;
inline constexpr std::uint8_t kTombstone            = 1u << 1;
inline constexpr std::uint8_t kInFlight             = 1u << 2;
inline constexpr std::uint8_t kSingleReceipt        = 1u << 3;
inline constexpr std::uint8_t kSpawnerObservedTaken = 1u << 4;
inline constexpr std::uint8_t kComplexBox           = 1u << 5;
inline constexpr std::uint8_t kBlockedStackable     = 1u << 6;
}  // namespace rec_flag

struct alignas(64) EntityRecord {
  pickup_identity::Observer observer{};        // 32B (0..31)
  std::uintptr_t root = 0;                     // 8B  (32..39)
  std::uint64_t  stampOrPayload = 0;           // 8B  (40..47): Blocked stamp OR HumanAI consumedPayload
  std::int32_t   localId = 0;                  // 4B  (48..51)
  std::uint32_t  aux = 0;                      // 4B  (52..55): open/block ms32, boxScan, or consumedHumanCount
  std::uint16_t  activeBoxToken = 0;           // 2B  (56..57)
  std::uint16_t  nextChild = 0;                // 2B  (58..59)
  EntityState    state = EntityState::Tracked; // 1B  (60)
  std::uint8_t   attempts = 0;                 // 1B  (61)
  std::uint8_t   flags = 0;                    // 1B  (62)
  std::uint8_t   biasedBoxState = 0;           // 1B  (63): 0 = unknown(-1), else state + 1

  bool hasFlag(std::uint8_t bit) const noexcept { return (flags & bit) != 0; }
  void setFlag(std::uint8_t bit, bool on) noexcept {
    if (on) flags |= bit; else flags &= static_cast<std::uint8_t>(~bit);
  }
  bool occupied() const noexcept { return hasFlag(rec_flag::kOccupied); }
  bool tombstone() const noexcept { return hasFlag(rec_flag::kTombstone); }
  bool inFlight() const noexcept { return hasFlag(rec_flag::kInFlight); }
  bool singleReceipt() const noexcept { return hasFlag(rec_flag::kSingleReceipt); }
  bool spawnerObservedTaken() const noexcept { return hasFlag(rec_flag::kSpawnerObservedTaken); }
  bool complexBox() const noexcept { return hasFlag(rec_flag::kComplexBox); }
  bool blockedStackable() const noexcept { return hasFlag(rec_flag::kBlockedStackable); }
  bool done() const noexcept { return state == EntityState::Done; }
  bool quarantined() const noexcept { return state == EntityState::Quarantined; }
  bool blocked() const noexcept { return state == EntityState::Blocked; }
  bool searching() const noexcept { return state == EntityState::Searching; }
  void setBoxState(std::int32_t s) noexcept {
    biasedBoxState = (s >= 0 && s < 254) ? static_cast<std::uint8_t>(s + 1) : 0u;
  }
  bool boxStateDiffers(std::int32_t s) const noexcept {
    const std::uint8_t enc = (s >= 0 && s < 254) ? static_cast<std::uint8_t>(s + 1) : 0u;
    return enc != biasedBoxState;
  }
};
static_assert(sizeof(EntityRecord) == 64, "EntityRecord must fit inside one 64B cache line");

std::array<EntityRecord, kHistoryCapacity> g_history{};
Lease g_historyIdentity;
std::size_t g_historyCount = 0, g_historyCursor = 0;
std::uint64_t g_historyEpoch = 0;

struct ActiveBox {
  CandidateRef   ref{};             // 24B
  std::uintptr_t lastChildTail = 0; // 8B
  std::uint64_t  lastChildFlags = 0;// 8B
  std::uint16_t  historySlot = 0;   // 2B
  std::uint16_t  token = 0;         // 2B
  std::uint16_t  lastChildCount = 0;// 2B
  std::uint8_t   complex = 0;       // 1B
  std::uint8_t   pad = 0;           // 1B
};
static_assert(sizeof(ActiveBox) == 48, "keep g_activeBoxes compact in .bss");
std::array<ActiveBox, kMaxActiveBoxes> g_activeBoxes{};
std::size_t g_activeBoxCount = 0;
std::uint16_t g_nextBoxToken = 0;

std::size_t activeBoxCount() noexcept { return g_activeBoxCount; }

ActiveBox* findActiveBox(const EntityRecord& rec) noexcept {
  if (!rec.activeBoxToken) return nullptr;
  const auto slot = static_cast<std::uint16_t>(&rec - g_history.data());
  for (std::size_t i = 0; i < g_activeBoxCount; ++i) {
    if (g_activeBoxes[i].historySlot == slot && g_activeBoxes[i].token == rec.activeBoxToken)
      return &g_activeBoxes[i];
  }
  return nullptr;
}
ActiveBox* rememberBox(EntityRecord& rec, const CandidateRef& ref, bool complex) noexcept {
  if (auto* existing = findActiveBox(rec)) {
    existing->complex = complex ? 1 : 0;
    rec.setFlag(rec_flag::kComplexBox, complex);
    return existing;
  }
  if (g_activeBoxCount == g_activeBoxes.size()) return nullptr;
  rec.setFlag(rec_flag::kComplexBox, complex);
  if (++g_nextBoxToken == 0) ++g_nextBoxToken;
  rec.activeBoxToken = g_nextBoxToken;
  auto& slot = g_activeBoxes[g_activeBoxCount++];
  slot = ActiveBox{};
  slot.ref = ref;
  slot.historySlot = static_cast<std::uint16_t>(&rec - g_history.data());
  slot.token = rec.activeBoxToken;
  slot.complex = complex ? 1 : 0;
  return &slot;
}
void forgetBox(EntityRecord& rec) noexcept {
  rec.activeBoxToken = 0;
}
void pruneActiveBoxes() noexcept {
  std::size_t live = 0;
  for (std::size_t i = 0; i < g_activeBoxCount; ++i) {
    const auto& box = g_activeBoxes[i];
    auto& rec = g_history[box.historySlot];
    if (rec.activeBoxToken != box.token) continue;
    if (!rec.occupied() || rec.root != box.ref.root || rec.localId != box.ref.id ||
        !pickup_identity::attached(rec.observer, box.ref.root)) {
      rec.activeBoxToken = 0;
      continue;
    }
    if (live != i) g_activeBoxes[live] = box;
    ++live;
  }
  g_activeBoxCount = live;
}

void synchronizeHistory(const Lease& lease) noexcept {
  if (!sameSession(g_historyIdentity, lease)) {
    for (std::size_t i = 0; i < g_activeBoxCount; ++i) {
      auto& rec = g_history[g_activeBoxes[i].historySlot];
      if (rec.activeBoxToken == g_activeBoxes[i].token) rec.activeBoxToken = 0;
    }
    g_activeBoxCount = 0;
    g_budget.resumeBoxToken = 0;
    g_budget.nextBoxProbe = 0;
    ++g_historyEpoch;
    g_historyIdentity = lease;
  }
}
bool observerReleased(const EntityRecord& rec) noexcept {
  const auto& node = rec.observer;
  return !rec.inFlight() && !node.shared && !node.object && !node.prev && !node.next;
}
bool finishFlight(EntityRecord& rec, const TargetIdentity& target, std::uint64_t epoch, bool submitted) noexcept {
  if (!rec.occupied() || !rec.inFlight() || rec.root != target.root || rec.localId != target.localId) return false;
  rec.setFlag(rec_flag::kInFlight, false);
  if (epoch == g_historyEpoch) return true;
  if (submitted) rec.state = EntityState::Quarantined;
  return false;
}
std::size_t historyBucket(const TargetIdentity& target) noexcept {
  auto value = static_cast<std::uint64_t>(target.root);
  value ^= value >> 33;
  value *= 0xff51afd7ed558ccdULL;
  value ^= value >> 33;
  return static_cast<std::size_t>(value) & (g_history.size() - 1);
}
void clearHistorySlot(EntityRecord& rec, bool detachObserver = false) noexcept {
  if (detachObserver) pickup_identity::detach(g_base.load(std::memory_order_acquire), rec.observer);
  const auto slot = static_cast<std::size_t>(&rec - g_history.data());
  const auto& next = g_history[(slot + 1) & (g_history.size() - 1)];
  rec = EntityRecord{};
  rec.setFlag(rec_flag::kTombstone, next.occupied() || next.tombstone());
  --g_historyCount;
}
void clearBlocked(EntityRecord& rec) noexcept {
  rec.state = EntityState::Tracked;
  rec.setFlag(rec_flag::kBlockedStackable, false);
  rec.stampOrPayload = 0;
}
void sweepDeadHistory(std::size_t budget) noexcept {
  for (std::size_t checked = 0; checked < budget; ++checked) {
    const auto slot = g_historyCursor++ & (g_history.size() - 1);
    auto& rec = g_history[slot];
    if (!rec.occupied()) {
      const auto& next = g_history[(slot + 1) & (g_history.size() - 1)];
      if (rec.tombstone() && !next.occupied() && !next.tombstone()) rec.setFlag(rec_flag::kTombstone, false);
      continue;
    }
    if (observerReleased(rec)) clearHistorySlot(rec, false);
  }
}
void reclaimHistory(const Lease& lease) noexcept {
  if (!validateLease(lease)) return;
  const std::size_t budget = g_historyCount >= (kMaximumObjects * 3 / 4) ? g_history.size() : 32u;
  sweepDeadHistory(budget);
}
void evictFarBlockedHistory(const Lease& lease) noexcept {
  if (!g_budget.hasPosition || !lease.level) return;
  constexpr double kEvictRadiusSq = 15.0 * 15.0;
  const auto engine = g_engine.load(std::memory_order_acquire);
  for (auto& rec : g_history) {
    if (!rec.occupied() || !rec.blocked() || rec.inFlight() || rec.activeBoxToken) continue;
    pickup_identity::Snapshot snap{};
    if (!pickup_identity::attached(rec.observer, rec.root) ||
        !pickup_identity::capture(engine, rec.root, lease.level, snap) ||
        snap.id != rec.localId) continue;
    std::array<float, 3> pos{};
    double distSq = 0.0;
    if (!targetDistanceSq(rec.root, g_budget.lastPosition, pos, distSq, false) || distSq <= kEvictRadiusSq) continue;
    clearHistorySlot(rec, true);
  }
}
EntityRecord* targetHistory(const TargetIdentity& target, const Lease& lease, bool create = true,
                            bool skipEntityCheck = false) noexcept {
  EntityRecord* vacant = nullptr;
  const auto start = historyBucket(target);
  for (std::size_t offset = 0; offset < g_history.size(); ++offset) {
    auto& rec = g_history[(start + offset) & (g_history.size() - 1)];
    if (!rec.occupied()) {
      if (!vacant) vacant = &rec;
      if (!rec.tombstone()) break;
      continue;
    }
    if (observerReleased(rec)) {
      clearHistorySlot(rec, false);
      if (!vacant) vacant = &rec;
      continue;
    }
    if (rec.root == target.root)
      return rec.localId == target.localId && pickup_identity::attached(rec.observer, target.root) ? &rec : nullptr;
  }
  if (!create) return nullptr;
  if (g_historyCount >= kMaximumObjects) {
    sweepDeadHistory(g_history.size());
    if (g_historyCount >= kMaximumObjects) evictFarBlockedHistory(lease);
    if (g_historyCount >= kMaximumObjects) return nullptr;
    // Always re-probe from start after clearing slots so linear probing never jumps over
    // a newly emptied non-tombstone slot preceding an earlier vacant pointer.
    vacant = nullptr;
    for (std::size_t offset = 0; offset < g_history.size(); ++offset) {
      auto& rec = g_history[(start + offset) & (g_history.size() - 1)];
      if (!rec.occupied()) { vacant = &rec; break; }
    }
  }
  if (!vacant) return nullptr;
  if (!skipEntityCheck && !isCurrentEntity(target, lease)) return nullptr;
  const bool wasTombstone = vacant->tombstone();
  *vacant = EntityRecord{};
  if (!pickup_identity::attach(g_base.load(), vacant->observer, target.root)) {
    pickup_identity::detach(g_base.load(), vacant->observer);
    *vacant = EntityRecord{};
    vacant->setFlag(rec_flag::kTombstone, wasTombstone);
    return nullptr;
  }
  vacant->setFlag(rec_flag::kOccupied, true);
  vacant->root = target.root;
  vacant->localId = target.localId;
  ++g_historyCount;
  return vacant;
}

struct StateRow {
  std::uint32_t id = 0;
  std::uint8_t flag4 = 0, flag5 = 0;
  std::uint16_t undefinedPadding = 0;
};
static_assert(sizeof(StateRow) == 8, "collectable native row is eight bytes");

bool collectableAlreadyOwned(const Lease& lease, std::uint32_t id) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  const auto aggregate = freshInventoryAggregate(base, lease.player);
  if (!aggregate) return false;
  std::uintptr_t wallet = 0;
  if (!readField(*aggregate, GameLayout::inventoryWalletsOffset + 2 * sizeof(std::uintptr_t), wallet) ||
      !wallet || !vptrMatch(wallet, base, 0x1728500)) return false;
  std::uintptr_t data = 0;
  std::uint32_t count = 0;
  if (!readField(wallet, 0x40, data) || !readField(wallet, 0x48, count) || count > 4096u ||
      (count != 0 && !data)) return false;
  std::array<StateRow, 32> rows{};
  for (std::uint32_t start = 0; start < count;) {
    const auto batch = (count - start) < rows.size() ? (count - start) : static_cast<std::uint32_t>(rows.size());
    if (!readSelfMemory(nullptr, data + static_cast<std::uintptr_t>(start) * sizeof(StateRow),
                        rows.data(), batch * sizeof(StateRow))) return false;
    for (std::uint32_t j = 0; j < batch; ++j) {
      if (rows[j].id == id) return true;
    }
    start += batch;
  }
  return false;
}

// O(1) Wallet Summary: reads only the 10 wallet headers + 1-block AmmoWallet rows
// (~15 reads instead of walking hundreds of MainWallet/NetWallet item pointers).
struct WalletSummary {
  std::uint64_t stamp = 0;
  std::uint64_t ammoHash = 0;
  std::uint32_t stateCount = 0;
};
bool isItemWalletVptr(std::uintptr_t table, std::uintptr_t base) noexcept {
  return table == base + 0x1728b70 || table == base + 0x1728dc0 ||
         table == base + 0x1728ac8 || table == base + 0x1729028;
}
bool readWalletSummary(const Lease& lease, WalletSummary& out, bool checkLease = false) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  const auto aggregate = freshInventoryAggregate(base, lease.player);
  if (!aggregate || (checkLease && !validateLease(lease)) ||
      !vptrMatch(lease.player + 0x930, base, 0x1701b70)) return false;
  struct AmmoRow { std::uint32_t key; std::int32_t amount; std::uintptr_t item; };
  static_assert(sizeof(AmmoRow) == 16, "verified ammo row is 16 bytes");
  std::array<std::uintptr_t, 10> wallets{};
  if (!readSelfMemory(nullptr, *aggregate + GameLayout::inventoryWalletsOffset,
                      wallets.data(), sizeof(wallets))) return false;
  std::uint64_t h = 1469598103934665603ull, ammoH = 1469598103934665603ull;
  std::uint32_t stateCount = 0;
  fnvMix(h, *aggregate);
  fnvMix(h, inventoryMutationEpoch());
  for (std::uintptr_t addr : wallets) {
    fnvMix(h, addr);
    if (!addr) continue;
    std::array<std::uint8_t, 0x60> hdr{};
    if (!pickup_reads::readBlock(addr, hdr)) return false;
    const auto table = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0);
    fnvMix(h, table);
    if (table == base + 0x1728d00 || table == base + 0x1728c40 || table == base + 0x1728e68) {
      const auto amount = pickup_reads::fieldAt<std::int32_t>(hdr, 0x40);
      if (amount < 0) return false;
      fnvMix(h, static_cast<std::uint32_t>(amount));
    } else if (table == base + 0x1728458) {
      const auto data = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x40);
      const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x48);
      if (count > 512u || (count != 0 && !data)) return false;
      fnvMix(ammoH, count);
      std::array<AmmoRow, 32> rows{};
      for (std::uint32_t start = 0; start < count;) {
        const auto batch = (count - start) < rows.size() ? (count - start) : static_cast<std::uint32_t>(rows.size());
        if (!readSelfMemory(nullptr, data + static_cast<std::uintptr_t>(start) * sizeof(AmmoRow),
                            rows.data(), batch * sizeof(AmmoRow))) return false;
        for (std::uint32_t j = 0; j < batch; ++j)
          fnvMix(ammoH, (static_cast<std::uint64_t>(rows[j].key) << 32) | static_cast<std::uint32_t>(rows[j].amount));
        start += batch;
      }
      fnvMix(h, ammoH);
    } else if (table == base + 0x1728500) {
      const auto data = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x40);
      const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x48);
      if (count > 4096u || (count != 0 && !data)) return false;
      stateCount = count;
      fnvMix(h, count);
    } else if (isItemWalletVptr(table, base)) {
      const auto data = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x40);
      const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x48);
      const auto limit = pickup_reads::fieldAt<std::int32_t>(hdr, 0x58);
      if (count > 4096u || (count != 0 && !data)) return false;
      fnvMix(h, (static_cast<std::uint64_t>(count) << 32) | static_cast<std::uint32_t>(limit));
    }
  }
  out = {h, ammoH, stateCount};
  return true;
}

// On-demand stack total probe ONLY invoked when a stackable item is already in EntityState::Blocked
// (zero calls during normal looting). Detects in-place stack decrements (e.g., consuming 1 medkit).
std::uint64_t blockedStackSignature(const Lease& lease, std::uintptr_t descAddr, std::uint64_t baseStamp) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  const auto aggregate = freshInventoryAggregate(base, lease.player);
  if (!aggregate) return baseStamp;
  std::array<std::uintptr_t, 10> wallets{};
  if (!readSelfMemory(nullptr, *aggregate + GameLayout::inventoryWalletsOffset,
                      wallets.data(), sizeof(wallets))) return baseStamp;
  std::uint64_t total = 0;
  std::array<std::uintptr_t, 32> ptrs{};
  for (std::uintptr_t addr : wallets) {
    if (!addr) continue;
    std::array<std::uint8_t, 0x50> hdr{};
    if (!pickup_reads::readBlock(addr, hdr) || !isItemWalletVptr(pickup_reads::fieldAt<std::uintptr_t>(hdr, 0), base))
      continue;
    const auto data = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x40);
    const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x48);
    if (!count || count > 4096u || !data) continue;
    for (std::uint32_t start = 0; start < count;) {
      const auto batch = (count - start) < ptrs.size() ? (count - start) : static_cast<std::uint32_t>(ptrs.size());
      if (!readSelfMemory(nullptr, data + static_cast<std::uintptr_t>(start) * sizeof(std::uintptr_t),
                          ptrs.data(), batch * sizeof(std::uintptr_t))) break;
      for (std::uint32_t j = 0; j < batch; ++j) {
        std::array<std::uint8_t, 0x28> itemHdr{};
        if (!ptrs[j] || !pickup_reads::readBlock(ptrs[j] + 0x40, itemHdr)) continue;
        if (pickup_reads::fieldAt<std::uintptr_t>(itemHdr, 0x20) == descAddr)
          total += static_cast<std::uint32_t>(pickup_reads::fieldAt<std::int32_t>(itemHdr, 0x00));
      }
      start += batch;
    }
  }
  fnvMix(baseStamp, total * 0x9e3779b97f4a7c15ull);
  return baseStamp;
}

struct Transaction {
  Lease lease;
  bool active = false;
  bool consumerReturned = false;
  bool observedAdd = false;
};
thread_local Transaction* g_transaction = nullptr;
struct TransactionScope {
  Transaction* old = g_transaction;
  explicit TransactionScope(Transaction& transaction) noexcept { g_transaction = &transaction; }
  ~TransactionScope() { g_transaction = old; }
};

std::uintptr_t observeNativeAdd(AddCore call, void* actor, void* payload, std::uint32_t origin,
                                bool inheritedFlag, std::uint32_t group, void* addContext) noexcept {
  auto* const tx = g_transaction;
  const bool scoped = tx != nullptr && tx->active && !tx->consumerReturned &&
                      reinterpret_cast<std::uintptr_t>(actor) == tx->lease.player;
  const auto result = call(actor, payload, origin, inheritedFlag, group, addContext);
  g_originalCalls.fetch_add(1, std::memory_order_relaxed);
  if (result != 0) {
    notifyInventoryMutation();
    if (scoped) tx->observedAdd = true;
  }
  return result;
}

bool targetConsumedQuick(const TargetIdentity& target, const Lease& lease,
                         const TargetPayload& payload, const EntityRecord& rec, bool hadActiveFlag) noexcept {
  if (!pickup_identity::attached(rec.observer, target.root)) return true;
  if (hadActiveFlag) {
    std::uint8_t activeObj = 1;
    if (readField(target.root, 0x50, activeObj) && !activeObj) return true;
  }
  if (target.cls == &kClasses[kContainerItemIndex] || isItemSpawnerClass(target.cls)) {
    const bool ci = target.cls == &kClasses[kContainerItemIndex];
    std::uint8_t taken = 0, enabled = 1, visible = 1;
    return (readField(target.root, ci ? 0x400 : 0x47d, taken) && (ci ? (taken & 1) != 0 : taken != 0)) ||
           (readField(target.root, 0x1b0, enabled) && !enabled) ||
           (readField(target.root, 0x1a8, visible) && !visible);
  }
  if (target.cls == &kClasses[1] || target.cls == &kClasses[2]) {
    std::int32_t state = 1;
    std::uintptr_t desc = 1;
    return (readField(target.root, 0x338, state) && state != 1) ||
           (readField(target.root, 0x3a8, desc) && desc == 0);
  }
  if (target.cls == &kClasses[3]) {
    if (!ordinaryDeadHuman(g_base.load(std::memory_order_acquire), target.root)) return true;
    std::uint32_t afterCount = payload.humanCount;
    if (readField(target.root, 0x678, afterCount) && afterCount < payload.humanCount) return true;
    using Select = void* (__fastcall*)(void*);
    return reinterpret_cast<std::uintptr_t>(
        gameFunction<Select>(0xec2200)(reinterpret_cast<void*>(target.root))) != payload.root.address;
  }
  if (target.cls == &kClasses[0]) {
    std::int32_t afterCount = payload.root.count;
    return !isCurrentEntity(target, lease, false) ||
           (readField(payload.root.address, 0, afterCount) && afterCount < payload.root.count);
  }
  if (target.cls == &kClasses[kCollectableObjectIndex]) {
    std::uint8_t visible = 1, enabled = 1;
    return (readField(target.root, 0x1a8, visible) && !visible) ||
           (readField(target.root, 0x1b0, enabled) && !enabled) || !isCurrentEntity(target, lease, false);
  }
  return false;
}

enum class ReceiptStatus { NotSubmitted, Confirmed, Blocked, SubmittedUnknown };
struct ReceiptResult {
  ReceiptStatus status = ReceiptStatus::NotSubmitted;
  explicit operator bool() const noexcept { return status == ReceiptStatus::Confirmed; }
};

constexpr std::uint32_t kBlockedRetryTtlMs = 2000u;

bool isBlockedUnchanged(const EntityRecord& rec, const Lease& lease,
                        const WalletSummary& summary, const TargetPayload* payload = nullptr) noexcept {
  if (!rec.blocked()) return false;
  const auto now32 = static_cast<std::uint32_t>(GetTickCount64());
  if (now32 - rec.aux >= kBlockedRetryTtlMs) return false;
  if (!rec.blockedStackable()) return summary.stamp == rec.stampOrPayload;
  if (!payload) return true;
  const auto sig = blockedStackSignature(lease, payload->root.descriptor.address, summary.stamp);
  return sig == rec.stampOrPayload;
}

void markBlocked(EntityRecord& rec, const Lease& lease, const WalletSummary& summary,
                 const TargetPayload& payload) noexcept {
  rec.state = EntityState::Blocked;
  rec.setFlag(rec_flag::kSingleReceipt, false);
  const bool stackable = payload.root.descriptor.maximum > 1 &&
                         payload.root.descriptor.type != kBulletType;
  rec.setFlag(rec_flag::kBlockedStackable, stackable);
  rec.stampOrPayload = stackable
      ? blockedStackSignature(lease, payload.root.descriptor.address, summary.stamp)
      : summary.stamp;
  rec.aux = static_cast<std::uint32_t>(GetTickCount64());
}

ReceiptResult submitTracked(const TargetIdentity& target, const void* nativeContext, const Lease& lease,
                            const TargetPayload& payload, EntityRecord* knownHistory = nullptr,
                            const WalletSummary* preSummary = nullptr, WalletSummary* afterSummaryOut = nullptr,
                            bool preValidated = false) noexcept {
  auto* history = knownHistory ? knownHistory : targetHistory(target, lease, true, preValidated);
  if (!history || history->done() || history->quarantined() || history->inFlight() ||
      history->attempts >= kMaximumAttempts) return {};
  WalletSummary before{};
  bool hasBefore = false;
  if (preSummary) {
    before = *preSummary;
    hasBefore = true;
  } else {
    hasBefore = readWalletSummary(lease, before, !preValidated);
  }
  if (history->blocked()) {
    if (hasBefore && isBlockedUnchanged(*history, lease, before, &payload)) return {};
    clearBlocked(*history);
  }
  auto watched = target;
  watched.observer = &history->observer;
  if (g_transaction != nullptr ||
      (!preValidated && (!nativeContextGate(nativeContext, lease) ||
                         !nativeTargetFilters(watched, lease) || !sameTargetPayload(payload))) ||
      pausePending(lease) || deferDispatch()) {
    if (!pausePending(lease) && !(g_dispatch && g_dispatch->deferred)) {
      ++history->attempts;
      if (history->attempts >= kMaximumAttempts) history->state = EntityState::Quarantined;
    }
    return {};
  }
  std::uint8_t preActive = 0;
  const bool hadActiveFlag = readField(target.root, 0x50, preActive) && preActive != 0;
  history->setFlag(rec_flag::kInFlight, true);
  const auto epoch = g_historyEpoch;
  Transaction tx;
  tx.lease = lease;
  tx.active = true;
  {
    TransactionScope scope(tx);
    g_submitted.fetch_add(1, std::memory_order_relaxed);
    dispatchConsumer(lease.player, interactionRoot(watched), nativeContext);
    tx.consumerReturned = true;
  }
  const bool inFlight = finishFlight(*history, target, epoch, true);
  if (!inFlight) return {ReceiptStatus::SubmittedUnknown};
  if (!validateLease(lease)) {
    history->state = EntityState::Quarantined;
    return {ReceiptStatus::SubmittedUnknown};
  }
  WalletSummary after{};
  const bool hasAfter = readWalletSummary(lease, after);
  if (afterSummaryOut && hasAfter) *afterSummaryOut = after;
  const bool walletChanged = hasBefore && hasAfter &&
      (after.stateCount != before.stateCount || after.ammoHash != before.ammoHash || after.stamp != before.stamp);
  if (!tx.observedAdd && !walletChanged && !targetConsumedQuick(watched, lease, payload, *history, hadActiveFlag)) {
    if (hasAfter) { markBlocked(*history, lease, after, payload); return {ReceiptStatus::Blocked}; }
    if (++history->attempts >= kMaximumAttempts) history->state = EntityState::Quarantined;
    return {ReceiptStatus::Blocked};
  }
  history->state = EntityState::Done;
  history->setFlag(rec_flag::kBlockedStackable, false);
  const bool respawns = isItemSpawnerClass(target.cls) && isCurrentEntity(watched, lease, false) && spawnerRespawns(target.root);
  std::uint8_t taken = 0;
  history->setFlag(rec_flag::kSpawnerObservedTaken, respawns && readField(target.root, 0x47d, taken) && taken != 0);
  const bool single = target.cls == &kClasses[0] || target.cls == &kClasses[1] ||
                      target.cls == &kClasses[kContainerItemIndex] ||
                      target.cls == &kClasses[kCollectableObjectIndex] ||
                      (isItemSpawnerClass(target.cls) && !respawns);
  history->setFlag(rec_flag::kSingleReceipt, single);
  history->stampOrPayload = payload.root.address;
  history->aux = payload.humanCount;
  // Partial DroppedItem stack take (remainder left on ground because bag/ammo filled):
  if (target.cls == &kClasses[0] && pickup_identity::attached(history->observer, target.root) &&
      isCurrentEntity(watched, lease, false)) {
    std::int32_t afterCount = 0;
    if (readField(payload.root.address, 0, afterCount) && afterCount > 0 && afterCount < payload.root.count && hasAfter)
      markBlocked(*history, lease, after, payload);
  }
  // Multi-item HumanAI: stay Tracked if more items remain after native advancement.
  if (payload.humanRoot && pickup_identity::attached(history->observer, target.root)) {
    std::uintptr_t array = 0;
    std::uint32_t count = 0;
    if (readField(payload.humanRoot, 0x670, array) && readField(payload.humanRoot, 0x678, count) && count <= payload.humanCount) {
      using Select = void* (__fastcall*)(void*);
      const auto next = reinterpret_cast<std::uintptr_t>(gameFunction<Select>(0xec2200)(reinterpret_cast<void*>(payload.humanRoot)));
      if (count < payload.humanCount || next != payload.root.address) history->state = EntityState::Tracked;
    }
  }
  return {ReceiptStatus::Confirmed};
}
