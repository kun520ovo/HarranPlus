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

int wmain(int count, wchar_t** arguments) {
  assert(count == 3);
  const bool expectDawnShift = std::wcscmp(arguments[1], L"present") == 0;
  const bool expectPeer = std::wcscmp(arguments[2], L"peer") == 0;
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  GetStartupInfoW(&startup);
  const DWORD before = timeGetTime();
  TIMECAPS capabilities{};
  assert(timeGetDevCaps(&capabilities, sizeof(capabilities)) == TIMERR_NOERROR);
  const DWORD after = timeGetTime();
  assert(after - before < 10000);
  assert(GetModuleHandleW(L"winmm.dll"));
  assert(!GetModuleHandleW(L"DyingLight_CustomGameplay.dll"));
  const HMODULE dawn = GetModuleHandleW(L"HarranPlus.asi");
  assert((dawn != nullptr) == expectDawnShift);
  if (dawn) {
    using State = unsigned (*)();
    using Initialize = void (*)();
    using Stop = BOOL (*)();
    using Diagnostics = BOOL (*)(CustomGameplayDiagnostics*, std::uint32_t);
    const auto state = reinterpret_cast<State>(GetProcAddress(dawn, "CustomGameplayModuleState"));
    const auto initialize = reinterpret_cast<Initialize>(GetProcAddress(dawn, "InitializeASI"));
    const auto stop = reinterpret_cast<Stop>(GetProcAddress(dawn, "CustomGameplayShutdown"));
    const auto diagnostics = reinterpret_cast<Diagnostics>(GetProcAddress(dawn, "CustomGameplayReadDiagnostics"));
    assert(initialize && state && stop && diagnostics && state() == 0);
    for (unsigned attempt=0; attempt<32; ++attempt) initialize();
    assert(state() == 0);
    CustomGameplayDiagnostics result{};
    assert(diagnostics(&result, sizeof(result)));
    assert(result.originalCalls == 0 && result.coreTargets == 0 && result.pickupTargets == 0);
    assert(result.structureBytes == sizeof(result) && result.abiVersion == 2);
    assert(stop() && state() == 6 && stop());
    initialize(); assert(state() == 6);
  }
  const HMODULE peer = GetModuleHandleW(L"PeerProbe.asi");
  if (const auto copy = GetModuleHandleW(L"SecondCopy.asi")) {
    using Initialize = void (*)();
    using State = unsigned (*)();
    using Stop = BOOL (*)();
    using Diagnostics = BOOL (*)(CustomGameplayDiagnostics*, std::uint32_t);
    const auto initialize = reinterpret_cast<Initialize>(GetProcAddress(copy,"InitializeASI"));
    const auto state = reinterpret_cast<State>(GetProcAddress(copy,"CustomGameplayModuleState"));
    const auto stop = reinterpret_cast<Stop>(GetProcAddress(copy,"CustomGameplayShutdown"));
    const auto diagnostics = reinterpret_cast<Diagnostics>(GetProcAddress(copy,"CustomGameplayReadDiagnostics"));
    assert(initialize && state && stop && diagnostics && copy != dawn);
    for (unsigned attempt=0; attempt<32; ++attempt) initialize();
    CustomGameplayDiagnostics result{};
    assert(state()==0 && diagnostics(&result,sizeof(result)));
    assert(result.moduleState==0 && result.coreTargets==0 && result.originalCalls==0);
    assert(stop() && state()==6); initialize(); assert(state()==6 && stop());
  }
  assert((peer != nullptr) == expectPeer);
  if (peer) {
    using Count = unsigned (*)();
    const auto attached = reinterpret_cast<Count>(GetProcAddress(peer, "ProbeAttachCount"));
    const auto initialized = reinterpret_cast<Count>(GetProcAddress(peer, "ProbeInitializeCount"));
    assert(attached && initialized && attached() == 1 && initialized() == 1);
  }
  std::printf("PASS: real UAL loaded HarranPlus=%u peer=%u; WINMM forwarding; no game process or original game calls.\n",
              expectDawnShift ? 1u : 0u, expectPeer ? 1u : 0u);
}
