#include "../../src/runtime/night_probe.hpp"
#include <cassert>
#include <cstring>
#include <limits>
#include <map>
#include <vector>
#include <cstdio>
using namespace dying_light;
struct Memory {
  std::map<std::uintptr_t, std::vector<unsigned char>> cells;
  unsigned calls = 0;
  unsigned failAt = 0;
  template<class T> void put(std::uintptr_t address, T value) {
    auto& bytes = cells[address]; bytes.resize(sizeof(value)); std::memcpy(bytes.data(), &value, sizeof(value));
  }
};
bool read(void* data, std::uintptr_t address, void* out, std::size_t count) noexcept {
  auto& memory = *static_cast<Memory*>(data);
  ++memory.calls;
  if (memory.failAt == memory.calls) return false;
  auto found = memory.cells.find(address);
  if (found == memory.cells.end() || found->second.size() != count) return false;
  std::memcpy(out, found->second.data(), count); return true;
}
int main() {
  Memory memory;
  runtime::NightBinding binding{0x100000};
  auto set = [&](unsigned phase, float dayTime = -1.0f) {
    memory.calls = 0; memory.failAt = 0;
    memory.put(binding.moduleBase + binding.globalPointerRva, std::uintptr_t{0x400000});
    memory.put(0x400000, binding.moduleBase + binding.expectedVtableRva);
    memory.put(0x400090, std::uint32_t{phase});
    if (dayTime >= 0.0f) memory.put(0x40008c, dayTime);
    else memory.cells.erase(0x40008c);
  };
  // Extended Night window (20:00-07:00): rawPhase 0 (morning 06:00-06:30) and
  // 2..7 (evening/night_is_comming/night_start/attack/night/final, 20:00-06:00)
  // are Night; rawPhase 1 (day) is Night when dayTime is in [06:00,07:00) or >=20:00.
  for (unsigned phase : {0u, 2u, 3u, 4u, 5u, 6u, 7u}) {
    set(phase); const auto night = runtime::sampleWorldPhase(binding, read, &memory);
    assert(night.isReadable && night.phase == policy::WorldPhase::Night);
    assert(night.rawPhase == phase && night.worldObject == 0x400000);
  }
  // rawPhase 1 with unreadable or zero dayTime or 07:00..19:59 stays Day.
  set(1u); assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Day);
  for (float dt : {0.0f, 7.0f / 24.0f, 12.0f / 24.0f, 19.99f / 24.0f}) {
    set(1u, dt);
    const auto day = runtime::sampleWorldPhase(binding, read, &memory);
    assert(day.isReadable && day.phase == policy::WorldPhase::Day && day.rawPhase == 1u);
  }
  // rawPhase 1 with dayTime in [06:00, 07:00) or >=20:00 is Night.
  for (float dt : {6.0f / 24.0f, 6.5f / 24.0f, 6.99f / 24.0f, 20.0f / 24.0f, 20.5f / 24.0f}) {
    set(1u, dt);
    const auto night = runtime::sampleWorldPhase(binding, read, &memory);
    assert(night.isReadable && night.phase == policy::WorldPhase::Night && night.rawPhase == 1u);
  }
  for (unsigned phase : {8u, 99u}) { set(phase); assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Unknown); }
  // Crossing 1->2 enters Night; 0->1 (at 07:00+) restores Day; initial 8 remains Unknown.
  for (unsigned phase : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 0u, 8u}) {
    set(phase, 0.5f); const auto sample = runtime::sampleWorldPhase(binding, read, &memory);
    assert((sample.phase == policy::WorldPhase::Night) == (phase == 0u || (phase >= 2u && phase <= 7u)));
    assert(sample.rawPhase == phase);
  }
  for (unsigned call = 1; call <= 5; ++call) { set(6); memory.failAt = call; assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Unknown); }
  set(6); memory.put(0x400000, std::uintptr_t{0xdeadbeef}); assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Unknown);
  set(6); memory.put(binding.moduleBase + binding.globalPointerRva, std::uintptr_t{0}); assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Unknown);
  binding.moduleBase = std::numeric_limits<std::uintptr_t>::max(); assert(runtime::sampleWorldPhase(binding, read, &memory).phase == policy::WorldPhase::Unknown);
  assert(runtime::sampleWorldPhase({}, nullptr, nullptr).phase == policy::WorldPhase::Unknown);
  std::puts("Night phase reader assertions passed; synthetic memory only.");
}
