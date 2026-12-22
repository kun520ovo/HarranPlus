#define wmain existingHealthMain
#include "../night-health/runtime.cpp"
#undef wmain

void pauseMovement();
void resumeMovement();
void interruptMovement();
void longMovementGap();
void replaceWorld();
void respawnPlayer();

bool checkDayRegen(const wchar_t* path) {
  const auto game = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
  check(game && validateGameIdentity(game), "game identity");
  Fixture health(reinterpret_cast<const unsigned char*>(game));
  FreeLibrary(game);
  const auto advance = [&](unsigned ticks) {
    for (unsigned index = 0; index < ticks; ++index) {
      syntheticClockUs += 50000;
      health.tick();
    }
  };
  const auto start = [&] {
    health.reset();
    health.world.put(0x90, std::uint32_t{1});
    health.world.put(0x8c, 0.5f);
    health.player.put(0x125c, 150.0f);
    health.tick();
    advance(30);
    check(health.hp() == 150.0f, "wait before pause");
  };
  bool passed = true;
  start();
  interruptMovement();
  advance(10);
  passed &= health.hp() == 152.0f;
  health.set(200.0f);
  passed &= health.hp() == 200.0f;
  health.set(160.0f);
  advance(1);
  passed &= health.hp() == 160.0f;
  advance(39);
  passed &= health.hp() == 160.0f;
  advance(1);
  passed &= health.hp() == 162.0f;
  health.set(175.0f);
  advance(1);
  passed &= health.hp() == 177.0f;
  for (bool gap : {false, true}) {
    start();
    if (!gap) pauseMovement();
    syntheticClockUs += 5000000;
    if (gap) longMovementGap();
    else resumeMovement();
    health.tick();
    advance(9);
    const float before = health.hp();
    advance(1);
    std::printf("REGEN gap=%u hp_1950ms=%.1f hp_2000ms=%.1f\n", gap, before, health.hp());
    passed &= before == 150.0f && health.hp() == 152.0f;
  }
  start();
  pauseMovement();
  advance(20);
  pauseMovement();
  passed &= health.hp() == 150.0f;
  resumeMovement();
  advance(10);
  passed &= health.hp() == 152.0f;
  pauseMovement();
  advance(4);
  passed &= health.hp() == 152.0f;
  resumeMovement();
  advance(1);
  passed &= health.hp() == 154.0f;
  for (auto reset : {replaceWorld, respawnPlayer}) {
    start();
    pauseMovement();
    reset();
    health.tick();
    advance(39);
    passed &= health.hp() == 150.0f;
    advance(1);
    passed &= health.hp() == 152.0f;
  }
  return passed;
}
