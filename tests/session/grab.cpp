#include "../../src/runtime/volatile_grab_hooks.cpp"
#include "../../src/runtime/dll_entry.cpp"

void changeClock(float hour);
void replaceWorld();
void respawnPlayer();
void pauseMovement();
void resumeMovement();
void interruptMovement();
void longMovementGap();
static std::uint64_t testTimeMs = 10000;

bool checkGrabProtection() {
  using namespace dying_light::runtime;
  setPickupGenerationObserver(&generationChanged);
  g_grabClock.store(+[]() noexcept { return testTimeMs; });
  int first = 0, second = 0, other = 0;
  const auto blocked = [](void* attacker, std::uint64_t elapsed) {
    return !verdictAllowed(evaluateAttackerGate(attacker, 10000 + elapsed, false));
  };
  const auto recordDeny = [](void* attacker, std::uint64_t nowMs) {
    ExclusiveLock lock(g_throttleLock);
    setAttackerLatchLocked(reinterpret_cast<std::uintptr_t>(attacker), nowMs, nowMs + kEnemyGrabDenyCooldownMs, false);
  };
  bool passed = true;
  for (const float boundary : {20.0f, 7.0f}) {
    changeClock(boundary - 1.0f / 60.0f);
    clearThrottleState();
    recordGrabAccepted(&first, 10000);
    changeClock(boundary);
    const bool protectedAfter = blocked(&other, 100);
    std::printf("GRACE boundary=%.0f protected_100ms=%u\n", boundary, protectedAfter);
    passed &= protectedAfter && blocked(&other, 9999) && !blocked(&other, 10000);
    clearThrottleState();
    recordDeny(&first, 10000);
    recordDeny(&second, 10000);
    changeClock(boundary - 1.0f / 60.0f);
    changeClock(boundary);
    passed &= !blocked(&other, 100);
    passed &= blocked(&first, 7999) && !blocked(&first, 8000);
    passed &= blocked(&second, 7999) && !blocked(&second, 8000);
  }
  clearThrottleState();
  recordGrabAccepted(&first, 10000);
  interruptMovement();
  passed &= blocked(&other, 100);
  testTimeMs = 11000;
  pauseMovement();
  testTimeMs = 17000;
  pauseMovement();
  passed &= blocked(&other, 7000);
  resumeMovement();
  passed &= blocked(&other, 15999) && !blocked(&other, 16000);
  clearThrottleState();
  testTimeMs = 10000;
  recordDeny(&first, 10000);
  recordDeny(&second, 10000);
  testTimeMs = 11000;
  pauseMovement();
  testTimeMs = 17000;
  pauseMovement();
  resumeMovement();
  passed &= blocked(&first, 13999) && !blocked(&first, 14000);
  passed &= blocked(&second, 13999) && !blocked(&second, 14000);
  clearThrottleState();
  recordGrabAccepted(&first, 10000);
  testTimeMs = 16000;
  longMovementGap();
  passed &= blocked(&other, 14500) && !blocked(&other, 15500);
  clearThrottleState();
  recordDeny(&first, 10000);
  testTimeMs = 16000;
  longMovementGap();
  passed &= blocked(&first, 12500) && !blocked(&first, 13500);
  clearThrottleState();
  testTimeMs = 10000;
  for (auto reset : {replaceWorld, respawnPlayer}) {
    recordGrabActive(10000);
    pauseMovement();
    resumeMovement();
    passed &= blocked(&other, 100);
    reset();
    passed &= !blocked(&other, 100);
  }
  setPickupGenerationObserver(nullptr);
  g_grabClock.store(&defaultGrabClockMs);
  return passed;
}
