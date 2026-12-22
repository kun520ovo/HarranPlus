// ContainerItem / ComplexContainer fields verified in box-loot11 native review.
bool boxNotOccupied(std::uintptr_t object, const Lease& lease) noexcept {
  std::uintptr_t shared = 0, owner = 0;
  return readPair(object, 0x1c8, shared, owner) && !(shared && owner && owner != lease.player);
}
template<class Visitor>
bool walkBoxChildren(std::uintptr_t parent, std::uint32_t maxCount, Visitor&& visit,
                     std::uint32_t* countOut = nullptr, std::uintptr_t* tailOut = nullptr) noexcept {
  std::array<std::uint8_t, 0x14> hdr{};
  if (!pickup_reads::readBlock(parent + 0x4a0, hdr)) return false;
  const auto head = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x00);
  const auto tail = pickup_reads::fieldAt<std::uintptr_t>(hdr, 0x08);
  const auto count = pickup_reads::fieldAt<std::uint32_t>(hdr, 0x10);
  if (!count || count > maxCount || !head || !tail) return false;
  std::uintptr_t node = head, previous = 0;
  for (std::uint32_t n = 0; n < count; ++n) {
    std::array<std::uint8_t, 0x30> cell{};
    if (node < 0x20 || !pickup_reads::readBlock(node - 0x20, cell)) return false;
    const auto shared = pickup_reads::fieldAt<std::uintptr_t>(cell, 0x00);
    const auto object = pickup_reads::fieldAt<std::uintptr_t>(cell, 0x08);
    const auto next = pickup_reads::fieldAt<std::uintptr_t>(cell, 0x20);
    const auto prev = pickup_reads::fieldAt<std::uintptr_t>(cell, 0x28);
    if (prev != previous || !visit(n, shared, object)) return false;
    previous = node;
    node = next;
  }
  if (node || previous != tail) return false;
  if (countOut) *countOut = count;
  if (tailOut) *tailOut = tail;
  return true;
}
bool boxMember(std::uintptr_t parent, std::uintptr_t child) noexcept {
  bool found = false;
  return walkBoxChildren(parent, 512, [&](std::uint32_t, std::uintptr_t shared, std::uintptr_t object) noexcept {
    if (object == child) { if (shared != child + 0x58 || found) return false; found = true; }
    return true;
  }) && found;
}
bool ordinaryWorldItemActive(std::uintptr_t root) noexcept {
  std::uint8_t activeObj = 0, visible = 0, enabled = 0;
  std::int32_t source = 1;
  return readField(root, 0x50, activeObj) && activeObj &&
         readField(root, 0x1a8, visible) && visible &&
         readField(root, 0x1b0, enabled) && enabled &&
         readField(root, 0x240, source) && source == 0;
}
bool readBoxChildReady(std::uintptr_t root, std::uintptr_t& parent) noexcept {
  std::uint8_t taken = 1;
  return ordinaryWorldItemActive(root) &&
         readField(root, 0x400, taken) && !(taken & 1) &&
         readField(root, 0x3f8, parent) && parent != 0;
}
bool boxItemParent(const TargetIdentity& target, const Lease& lease, pickup_identity::Snapshot& identity,
                   const pickup_identity::Snapshot* verifiedParent = nullptr) noexcept {
  const auto base = g_base.load(std::memory_order_acquire);
  std::uintptr_t parent = 0;
  if (target.cls != &kClasses[kContainerItemIndex] || !readBoxChildReady(target.root, parent)) return false;
  if (verifiedParent && verifiedParent->root == parent) {
    identity = *verifiedParent;
    return true;
  }
  std::uint8_t activeParent = 0;
  std::int32_t state = 0, parentSource = 1;
  return (targetClass(base, parent, kClasses[kComplexContainerIndex]) ||
          targetClass(base, parent, kClasses[kComplexContainerAreaIndex])) &&
         readField(parent, 0x338, state) && state == 1 &&
         readField(parent, 0x50, activeParent) && activeParent &&
         readField(parent, 0x240, parentSource) && parentSource == 0 &&
         boxNotOccupied(parent, lease) &&
         pickup_identity::capture(g_engine.load(), parent, lease.level, identity) &&
         boxMember(parent, target.root);
}
bool sameBoxItemParent(const TargetIdentity& target, const Lease& lease,
                       const pickup_identity::Snapshot* verifiedParent = nullptr) noexcept {
  if (target.cls != &kClasses[kContainerItemIndex]) return true;
  if (verifiedParent && verifiedParent->root == target.boxParent.root &&
      pickup_identity::same(*verifiedParent, target.boxParent)) {
    std::uintptr_t parent = 0;
    return readBoxChildReady(target.root, parent) && parent == target.boxParent.root;
  }
  pickup_identity::Snapshot current;
  return target.boxParent.root && boxItemParent(target, lease, current) &&
         pickup_identity::same(current, target.boxParent);
}
bool ordinaryClosedBox(const TargetIdentity& target, const Lease& lease,
                       const std::array<float, 3>* cachedPlayerPos = nullptr,
                       bool skipEntityCheck = false) noexcept {
  if (target.cls != &kClasses[2] && !isComplexBoxClass(target.cls)) return false;
  std::int32_t state = 0, source = 1;
  std::uint8_t activeObject = 0;
  if ((!skipEntityCheck && !isCurrentEntity(target, lease)) || !boxNotOccupied(target.root, lease) ||
      !readField(target.root, 0x338, state) || state != 2 ||
      !readField(target.root, 0x50, activeObject) || !activeObject ||
      !readField(target.root, 0x240, source) || source != 0) return false;
  if (target.cls == &kClasses[2] && !ordinaryContainerRewardSafe(target.root, 2)) return false;
  return targetWithinRadius(target, lease, cachedPlayerPos);
}
bool ordinaryItemSpawner(const TargetIdentity& target) noexcept {
  std::uint8_t taken = 1;
  return !isItemSpawnerClass(target.cls) ||
         (ordinaryWorldItemActive(target.root) && readField(target.root, 0x47d, taken) && taken == 0);
}
bool spawnerRespawns(std::uintptr_t root) noexcept {
  float interval = 0.0f;
  return readField(root, 0x458, interval) && std::isfinite(interval) && interval > 0.0f;
}
bool ordinaryCollectableObject(const TargetIdentity& target) noexcept {
  std::int32_t id = -1;
  return target.cls != &kClasses[kCollectableObjectIndex] ||
         (ordinaryWorldItemActive(target.root) && readField(target.root, 0x330, id) && id >= 0);
}
