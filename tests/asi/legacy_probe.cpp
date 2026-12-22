#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern "C" __declspec(dllexport) unsigned CustomGameplayModuleState() noexcept { return 0; }
extern "C" __declspec(dllexport) BOOL CustomGameplayReadDiagnostics(void*,unsigned) noexcept { return FALSE; }
extern "C" __declspec(dllexport) BOOL CustomGameplayShutdown() noexcept { return TRUE; }
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
