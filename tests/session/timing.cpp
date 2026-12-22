#define DSH_SCHEDULER_NO_MAIN
#include "../autoloot/scheduler.cpp"

bool checkDayRegen(const wchar_t* path);
bool checkGrabProtection();

void pauseMovement() { scheduler_fixture::tick(0.0f); }
void resumeMovement() { scheduler_fixture::tick(); }
void interruptMovement() {
  auto& current = *fixture::world;
  const auto before = g_budget.identity;
  const auto scans = g_scans.load();
  current.field(scheduler_fixture::moveCtrl, 0x10, std::uint8_t{0});
  resumeMovement();
  CHECK(g_scans.load() == scans + 1);
  current.field(scheduler_fixture::cinematic, 0x10, std::uint8_t{1});
  resumeMovement();
  CHECK(g_scans.load() == scans + 1);
  current.field(scheduler_fixture::cinematic, 0x10, std::uint8_t{0});
  current.field(scheduler_fixture::moveCtrl, 0x10, std::uint8_t{1});
  resumeMovement();
  CHECK(sameLifetime(before, g_budget.identity) && before.generation == g_budget.identity.generation);
}
void longMovementGap() {
  g_budget.lastTick = GetTickCount64() - 5000;
  resumeMovement();
}
void changeClock(float hour) {
  auto& current = *fixture::world;
  current.field(current.lease.world, 0x8c, hour / 24.0f);
  current.field(current.lease.world, NightBinding{}.phaseOffset, hour >= 20.0f ? 2u : 1u);
  resumeMovement();
}
void replaceWorld() {
  auto& current = *fixture::world;
  current.lease.world = current.allocate(0x100);
  current.game.put(NightBinding{}.globalPointerRva, current.lease.world);
  current.field(current.lease.world, 0, current.game.base + NightBinding{}.expectedVtableRva);
  changeClock(12.0f);
}
void respawnPlayer() {
  auto& current = *fixture::world;
  current.field(current.player, 0x125c, 0.0f);
  resumeMovement();
  CHECK(!g_budget.identity.player);
  current.field(current.player, 0x125c, 100.0f);
  resumeMovement();
}

int wmain(int argc, wchar_t** argv) {
  CHECK(argc == 2);
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  fixture::World current;
  scheduler_fixture::prepare(current);
  changeClock(12.0f);
  CHECK(g_budget.identity.generation != 0);
  const bool health = checkDayRegen(argv[1]);
  const bool grace = checkGrabProtection();
  std::printf("SESSION_TIMING regen=%u grab=%u private_host=1\n", health, grace);
  return health && grace ? 0 : 1;
}
