#include "night_probe.hpp"
#include "pickup_reads.hpp"
#include <limits>

namespace dying_light::runtime {
namespace {
bool add(std::uintptr_t base, std::uintptr_t offset, std::uintptr_t& out) noexcept {
  if (base == 0 || offset > std::numeric_limits<std::uintptr_t>::max() - base) return false;
  out = base + offset;
  return true;
}
}
PhaseSample sampleWorldPhase(const NightBinding& binding, ReadMemory read, void* context) noexcept {
  PhaseSample result;
  if (read == nullptr) return result;
  std::uintptr_t slot = 0;
  std::uintptr_t expectedVtable = 0;
  std::uintptr_t object = 0;
  std::uintptr_t vtable = 0;
  std::uintptr_t phaseAddress = 0;
  if (!add(binding.moduleBase, binding.globalPointerRva, slot) ||
      !add(binding.moduleBase, binding.expectedVtableRva, expectedVtable) ||
      !read(context, slot, &object, sizeof(object)) || object == 0 ||
      !read(context, object, &vtable, sizeof(vtable)) || vtable != expectedVtable ||
      !add(object, binding.phaseOffset, phaseAddress) ||
      !read(context, phaseAddress, &result.rawPhase, sizeof(result.rawPhase))) return result;
  // 两次指针/虚表核验避免把切换中的世界对象当作稳定帧。
  std::uintptr_t currentObject = 0;
  std::uintptr_t currentVtable = 0;
  if (!read(context, slot, &currentObject, sizeof(currentObject)) || currentObject != object ||
      !read(context, object, &currentVtable, sizeof(currentVtable)) || currentVtable != vtable) return result;
  result.worldObject = object;
  result.isReadable = true;
  std::uintptr_t dayTimeAddress = 0;
  float dayTime = -1.0f;
  if (add(object, 0x8c, dayTimeAddress) && read(context, dayTimeAddress, &dayTime, sizeof(dayTime)) &&
      dayTime >= 0.0f && dayTime <= 1.0f) {
    result.dayTime = dayTime;
  }
  // Extended Night window: game clock 20:00-07:00.
  // Native EDayPhase: 0=morning (06:00-06:30), 1=day (06:30-20:00),
  // 2=evening (20:00-20:30), 3=night_is_comming (20:30-21:00),
  // 4=night_start, 5=night_attack, 6=night, 7=night_final (21:00-06:00).
  // During rawPhase==1 (day), dayTime in [06:00, 07:00) or >=20:00 also counts as Night
  // (requiring >=06:00 safely preserves Day for zero-initialized synthetic test worlds).
  // Native event mapper 426B50 uses 8 only for an uninitialized/unknown event.
  constexpr float kMorningStartDayTime = 6.0f / 24.0f;
  constexpr float kNightEndDayTime = 7.0f / 24.0f;
  constexpr float kNightStartDayTime = 20.0f / 24.0f;
  if (result.rawPhase == 0 || (result.rawPhase >= 2 && result.rawPhase <= 7)) {
    result.phase = policy::WorldPhase::Night;
  } else if (result.rawPhase == 1) {
    const bool extendedNightClock =
        result.dayTime >= kNightStartDayTime ||
        (result.dayTime >= kMorningStartDayTime && result.dayTime < kNightEndDayTime);
    result.phase = extendedNightClock ? policy::WorldPhase::Night : policy::WorldPhase::Day;
  }
  return result;
}
bool readLocalMemory(void*, std::uintptr_t address, void* output, std::size_t count) noexcept {
  return pickup_reads::readMemory(address, output, count);
}
}
