#define main old_fixture_main
#include "../loot/implementation/parent/pickup_parent_tests.cpp"
#undef main
using namespace dying_light::runtime;
DWORD WINAPI smallWorker(void* raw) {
  using namespace fixture;
  auto& w = *static_cast<World*>(raw);
  g_insideTick = true; g_gameThread.store(GetCurrentThreadId()); w.lease.thread = GetCurrentThreadId(); g_budget.identity = w.lease;
  TargetIdentity target{w.target, &kClasses[1], 42, 0x20000u};
  resetTargetHistory(); synchronizeHistory(w.lease);
  CHECK(validateLease(w.lease));
  TargetPayload payload;
  WalletSummary summary{};
  CHECK(readTargetPayload(target, payload) && sameTargetPayload(payload) && readWalletSummary(w.lease, summary, true));
  CHECK(static_cast<bool>(submitTracked(target, w.context.data(), w.lease, payload)));
  CHECK(w.fixtureConsumers == 1 && w.fixtureGenerators == 1 && w.fixtureAdds == 2);
  CHECK(w.field<std::int32_t>(w.money, 0x40) == 750); CHECK(g_transaction == nullptr);
  // Exercise production addCore passthrough path on this 64 KiB stack.
  g_dispatch = nullptr; g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&recordingAdd));
  CHECK(hookAddCore(reinterpret_cast<void*>(0x1234), reinterpret_cast<void*>(0x5678), 2u, false, 0u,
                    reinterpret_cast<void*>(0xabcdef)) == opaque);
  CHECK(seen.add == 1);
  return 0;
}
int main() {
  using namespace fixture;
  World w;
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  HANDLE thread = CreateThread(nullptr, 65536, smallWorker, &w, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); CHECK(thread);
  CHECK(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
  DWORD code = 1; CHECK(GetExitCodeThread(thread, &code) && code == 0); CloseHandle(thread);
  std::puts("PASS production pickup 64KiB stack: payload/summary/submit and addCore passthrough; no original game executed.");
}
