#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "../../third_party/minhook-1.3.4/include/MinHook.h"
#ifdef NDEBUG
#error Active assertions required
#endif
static DWORD WINAPI parkedThread(void*) { return 0; }
static void detour() {}
int main() {
  auto* target=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));assert(target);
  std::memset(target,0x90,64);target[32]=0xc3;
  unsigned char before[64];std::memcpy(before,target,64);
  assert(MH_Initialize()==MH_OK);void* trampoline=nullptr;
  assert(MH_CreateHook(target,reinterpret_cast<void*>(&detour),&trampoline)==MH_OK && trampoline);
  HANDLE thread=CreateThread(nullptr,0,&parkedThread,nullptr,CREATE_SUSPENDED,nullptr);assert(thread);
  CONTEXT original{};original.ContextFlags=CONTEXT_CONTROL;assert(GetThreadContext(thread,&original));
  CONTEXT frame=original;frame.Rip=reinterpret_cast<DWORD64>(target);assert(SetThreadContext(thread,&frame));
  assert(MH_EnableHook(target)==MH_OK);
  frame.ContextFlags=CONTEXT_CONTROL;assert(GetThreadContext(thread,&frame));
  assert(frame.Rip==reinterpret_cast<DWORD64>(trampoline));
  assert(MH_DisableHook(target)==MH_OK);assert(GetThreadContext(thread,&frame));
  assert(frame.Rip==reinterpret_cast<DWORD64>(target));
  assert(std::memcmp(target,before,64)==0);
  // A suspended thread at MinHook's relay must also be moved off that buffer.
  assert(MH_EnableHook(target)==MH_OK && target[0]==0xe9);
  std::int32_t displacement=0;std::memcpy(&displacement,target+1,4);
  const auto relay=reinterpret_cast<DWORD64>(target+5)+displacement;
  frame.Rip=relay;assert(SetThreadContext(thread,&frame));
  assert(MH_DisableHook(target)==MH_OK);assert(GetThreadContext(thread,&frame));
  assert(frame.Rip==reinterpret_cast<DWORD64>(target));
  assert(MH_RemoveHook(target)==MH_OK);assert(std::memcmp(target,before,64)==0);
  assert(SetThreadContext(thread,&original));assert(ResumeThread(thread)==1);
  assert(WaitForSingleObject(thread,5000)==WAIT_OBJECT_0);CloseHandle(thread);
  assert(MH_Uninitialize()==MH_OK);VirtualFree(target,0,MEM_RELEASE);
  std::puts("Actual suspended Win64 thread: target -> trampoline on enable; trampoline and relay -> original on disable; freed only after migration; target code never executed.");
}
