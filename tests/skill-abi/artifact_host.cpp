#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <array>
#include <filesystem>
#include <fstream>
#include <vector>
#ifdef NDEBUG
#error Active assertions required
#endif
struct Snapshot {
  std::uint64_t rax,rcx,rdx,r8,r9,r10,r11,flags;
  std::array<std::array<std::uint64_t,2>,6> xmm;
  std::uint32_t mxcsr,padding;
};
extern "C" void SkillAbiCall(void*,void*,int,Snapshot*,void*,void*);
extern "C" void SkillSaveCaller(void*,void*,int,void*);
int wmain(int argc,wchar_t** argv){
  assert(argc==6);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  auto plugin=LoadLibraryW(argv[1]);assert(plugin);
  using State=unsigned(*)();auto state=reinterpret_cast<State>(GetProcAddress(plugin,"CustomGameplayModuleState"));assert(state&&state()==0);
  auto base=reinterpret_cast<std::uintptr_t>(plugin);
  void* hook=reinterpret_cast<void*>(base+std::wcstoull(argv[2],nullptr,0));
  auto** slot=reinterpret_cast<void**>(base+std::wcstoull(argv[3],nullptr,0));assert(*slot==nullptr);
  std::ifstream stream(std::filesystem::path(argv[4]),std::ios::binary);
  std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(stream)),{});assert(bytes.size()==0xe1);
  auto* code=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));assert(code);
  std::memcpy(code,bytes.data(),bytes.size());assert(FlushInstructionCache(GetCurrentProcess(),code,bytes.size()));
  // ID150 uses only the private table and entry, with no RIP-relative world read.
  std::array<std::uintptr_t,896> entries{};std::array<unsigned char,32> entry{};
  float value=150.0f;std::memcpy(entry.data()+8,&value,4);entries.fill(reinterpret_cast<std::uintptr_t>(entry.data()));void* table=entries.data();
  std::array<unsigned char,64> destination{};*slot=code;
  int result=0;
  if(!std::wcscmp(argv[5],L"save-store")){
    std::puts("PRIVATE save-style caller will store through R10 after shipped ASI getter");std::fflush(stdout);
    SkillSaveCaller(hook,&table,150,destination.data());
    std::uint32_t got=0;std::memcpy(&got,destination.data()+16,4);assert(got==150);
    std::puts("PASS shipped ASI save-style R10 store=150");
  }else{
    assert(!std::wcscmp(argv[5],L"registers"));Snapshot native{},modified{};
    SkillAbiCall(code,&table,150,&native,destination.data(),reinterpret_cast<void*>(0xabcdef0123456789ull));
    SkillAbiCall(hook,&table,150,&modified,destination.data(),reinterpret_cast<void*>(0xabcdef0123456789ull));
    std::printf("native R10=%llx R11=%llx; shipped R10=%llx R11=%llx\n",native.r10,native.r11,modified.r10,modified.r11);
    const bool same=native.rax==modified.rax&&native.rcx==modified.rcx&&native.rdx==modified.rdx&&native.r8==modified.r8&&
      native.r9==modified.r9&&native.r10==modified.r10&&native.r11==modified.r11&&(native.flags&0x8d5)==(modified.flags&0x8d5)&&
      native.xmm==modified.xmm&&native.mxcsr==modified.mxcsr;
    std::puts(same?"PASS shipped ASI preserves exact original getter post-state":"FAIL shipped ASI changes original getter post-state");
    result=same?0:10;
  }
  *slot=nullptr;assert(FreeLibrary(plugin));assert(VirtualFree(code,0,MEM_RELEASE));return result;
}
