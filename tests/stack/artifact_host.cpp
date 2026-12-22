#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <cstdint>
#include <atomic>
#ifdef NDEBUG
#error Active assertions required
#endif
using AddCore = std::uintptr_t (__fastcall*)(void*, void*, std::uint32_t, bool, std::uint32_t, void*);
void* callback = nullptr;
std::atomic<unsigned> originalCalls{0};
std::uintptr_t pluginBase = 0;
char exceptionLine[1024]; std::uint64_t stackWords[8];
char* putHex(char* p, std::uint64_t x) { const char* d = "0123456789abcdef"; for (int s = 60; s >= 0; s -= 4) *p++ = d[(x >> s) & 15]; return p; }
char* putText(char* p, const char* s) { while (*s) *p++ = *s++; return p; }
LONG CALLBACK capture(EXCEPTION_POINTERS* e) {
  if (e->ExceptionRecord->ExceptionCode != EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
  char* p = putText(exceptionLine, "PRIVATE_OVERFLOW rip_rva="); p = putHex(p, e->ContextRecord->Rip - pluginBase);
  SIZE_T n = 0; ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(e->ContextRecord->Rsp), stackWords, sizeof(stackWords), &n);
  p = putText(p, " stack_words="); for (unsigned i = 0; i < n / 8; ++i) { p = putHex(p, stackWords[i]); *p++ = ' '; }
  *p++ = '\n'; DWORD wrote = 0; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), exceptionLine, static_cast<DWORD>(p - exceptionLine), &wrote, nullptr);
  return EXCEPTION_CONTINUE_SEARCH;
}
__declspec(noinline) std::uintptr_t __fastcall originalAddCore(void* actor, void* payload, std::uint32_t origin,
                                                               bool inherited, std::uint32_t group, void* context) {
  assert(actor == reinterpret_cast<void*>(0x1234) && payload == reinterpret_cast<void*>(0x5678));
  assert(origin == 2u && inherited && group == 7u && context == reinterpret_cast<void*>(0x9abc));
  ++originalCalls;
  return 0xfedcba9876543210ull;
}
DWORD WINAPI run(void*) {
  DWORD wrote = 0; const char* marker = "PRIVATE_THREAD_ENTER\n";
  WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), marker, 21, &wrote, nullptr);
  for (unsigned i = 0; i < 16; ++i) {
    assert(reinterpret_cast<AddCore>(callback)(
               reinterpret_cast<void*>(0x1234), reinterpret_cast<void*>(0x5678),
               2u, true, 7u, reinterpret_cast<void*>(0x9abc)) == 0xfedcba9876543210ull);
  }
  return 0;
}
int wmain(int argc, wchar_t** argv) {
  assert(argc == 6); SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  auto plugin = LoadLibraryW(argv[1]); assert(plugin);
  auto state = reinterpret_cast<unsigned(*)()>(GetProcAddress(plugin, "CustomGameplayModuleState")); assert(state && state() == 0);
  const auto base = reinterpret_cast<std::uintptr_t>(plugin);
  pluginBase = base; assert(AddVectoredExceptionHandler(1, capture));
  callback = reinterpret_cast<void*>(base + std::wcstoull(argv[2], nullptr, 0));
  auto* originalSlot = reinterpret_cast<void**>(base + std::wcstoull(argv[3], nullptr, 0));
  const SIZE_T stack = static_cast<SIZE_T>(std::wcstoull(argv[4], nullptr, 0));
  assert(!std::wcscmp(argv[5], L"addcore"));
  const auto previous = *originalSlot;
  *originalSlot = reinterpret_cast<void*>(&originalAddCore);
  std::printf("PRIVATE artifact callback=%llx original_slot=%llx stack=%llu kind=%ls; no game loaded\n",
              std::wcstoull(argv[2], nullptr, 0), std::wcstoull(argv[3], nullptr, 0),
              static_cast<unsigned long long>(stack), argv[5]);
  std::fflush(stdout);
  HANDLE thread = CreateThread(nullptr, stack, run, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); assert(thread);
  assert(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
  DWORD code = 1; assert(GetExitCodeThread(thread, &code) && code == 0); CloseHandle(thread);
  assert(originalCalls == 16 && state() == 0); *originalSlot = previous;
  assert(FreeLibrary(plugin));
  std::puts("PASS shipped ASI callback forwards every argument/result on bounded native stack.");
}
