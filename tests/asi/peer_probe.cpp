#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static LONG attachCount = 0;
static LONG initializeCount = 0;

extern "C" __declspec(dllexport) void InitializeASI() {
  InterlockedIncrement(&initializeCount);
}

extern "C" __declspec(dllexport) unsigned ProbeAttachCount() {
  return static_cast<unsigned>(attachCount);
}

extern "C" __declspec(dllexport) unsigned ProbeInitializeCount() {
  return static_cast<unsigned>(initializeCount);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    InterlockedIncrement(&attachCount);
  }
  return TRUE;
}
