// Actual UAL host: both copies must be present. No game process/code is used.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include "../../src/runtime/diagnostics.hpp"
#ifdef NDEBUG
#error Active assertions are required
#endif

static void checkCopy(HMODULE module) {
  using Initialize = void (*)();
  using State = unsigned (*)();
  using Stop = BOOL (*)();
  using Diagnostics = BOOL (*)(CustomGameplayDiagnostics*, std::uint32_t);
  const auto initialize = reinterpret_cast<Initialize>(GetProcAddress(module, "InitializeASI"));
  const auto state = reinterpret_cast<State>(GetProcAddress(module, "CustomGameplayModuleState"));
  const auto stop = reinterpret_cast<Stop>(GetProcAddress(module, "CustomGameplayShutdown"));
  const auto diagnostics = reinterpret_cast<Diagnostics>(GetProcAddress(module, "CustomGameplayReadDiagnostics"));
  assert(initialize && state && stop && diagnostics && state() == 0);
  for (unsigned i = 0; i < 32; ++i) initialize();
  CustomGameplayDiagnostics result{};
  assert(state() == 0 && diagnostics(&result, sizeof(result)));
  assert(result.abiVersion == 2 && result.structureBytes == sizeof(result));
  assert(result.moduleState == 0 && result.originalCalls == 0 && result.coreTargets == 0 && result.pickupTargets == 0);
  assert(stop() && state() == 6 && stop());
  initialize();
  assert(state() == 6);
}

int wmain(int argc, wchar_t** argv) {
  assert(argc == 3 && std::wcscmp(argv[1], L"present") == 0 && std::wcscmp(argv[2], L"none") == 0);
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  GetStartupInfoW(&startup);
  const DWORD before = timeGetTime();
  TIMECAPS capabilities{};
  assert(timeGetDevCaps(&capabilities, sizeof(capabilities)) == TIMERR_NOERROR);
  assert(timeGetTime() - before < 10000 && GetModuleHandleW(L"winmm.dll"));
  assert(!GetModuleHandleW(L"DyingLight_CustomGameplay.dll") && !GetModuleHandleW(L"PeerProbe.asi"));
  const auto first = GetModuleHandleW(L"HarranPlus.asi");
  const auto second = GetModuleHandleW(L"SecondCopy.asi");
  assert(first && second && first != second);
  checkCopy(first);
  checkCopy(second);
  std::puts("PASS: SecondCopy.asi loaded separately; both copies inert and stopped.");
  std::puts("PASS: real UAL loaded HarranPlus=1 peer=0; WINMM forwarding; no game process or original game calls.");
}
