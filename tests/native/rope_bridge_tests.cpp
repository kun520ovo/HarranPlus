#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifdef NDEBUG
#error This test requires active assertions
#endif
extern "C" { void* DyingLightRopeDebitTrampoline = nullptr; }
static void* expectedController = nullptr;
static float requestedCost = 0.0f;
static float seenOriginalCost = 0.0f;
extern "C" float DyingLightAdjustRopeCost(void* controller, float originalCost) noexcept {
  assert(controller == expectedController);
  seenOriginalCost = originalCost;
  return requestedCost;
}
extern "C" unsigned TestRopeBridge(void* controller, float cost);
int main() {
  alignas(16) unsigned char controller[0x80]{};
  expectedController = controller;
  auto setEnergy = [&](float value) { std::memcpy(controller + 0x40, &value, sizeof(value)); };
  auto energy = [&]() { float value; std::memcpy(&value, controller + 0x40, sizeof(value)); return value; };
  requestedCost = 1.0f; setEnergy(3.0f);
  assert(TestRopeBridge(controller, 0.8f) == 1); assert(energy() == 2.0f); assert(seenOriginalCost == 0.8f);
  assert(TestRopeBridge(controller, 0.8f) == 1); assert(energy() == 1.0f);
  assert(TestRopeBridge(controller, 0.8f) == 0); assert(energy() == 0.0f);
  requestedCost = 0.0f; setEnergy(3.0f);
  for (unsigned i = 0; i < 20; ++i) { assert(TestRopeBridge(controller, 0.8f) == 1); assert(energy() == 3.0f); }
  std::puts("Rope debit bridge call ABI, three charges, unlimited-cost and comparison flags passed on synthetic code.");
}
