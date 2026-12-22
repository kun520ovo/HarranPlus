#include "../../src/runtime/game_hooks.cpp"
#include <cassert>
#include <cstdio>
#include <array>
#include <cstdint>
#include <cstring>
#include <thread>
#include "../../src/runtime/version_guard.hpp"
#ifdef NDEBUG
#error Active assertions required
#endif
using namespace dying_light::runtime;
struct Snapshot {
  std::uint64_t rax,rcx,rdx,r8,r9,r10,r11,flags;
  std::array<std::array<std::uint64_t,2>,6> xmm;
  std::uint32_t mxcsr,padding;
};
extern "C" void SkillAbiCall(void*,void*,int,Snapshot*,void*,void*);
extern "C" void SkillSaveCaller(void*,void*,int,void*);
struct Buffer {
  unsigned char* data;std::size_t size;
  explicit Buffer(std::size_t n):data(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE))),size(n){assert(data);}
  ~Buffer(){VirtualFree(data,0,MEM_RELEASE);}
  std::uintptr_t address()const{return reinterpret_cast<std::uintptr_t>(data);}
  template<class T>void put(std::size_t off,T value){assert(off+sizeof(T)<=size);std::memcpy(data+off,&value,sizeof(value));}
};
unsigned comparisons=0;
void compare(const Snapshot& a,const Snapshot& b){
  // Only architecturally defined arithmetic flags; reserved flag bits may differ.
  assert(a.rax==b.rax&&a.rcx==b.rcx&&a.rdx==b.rdx&&a.r8==b.r8&&a.r9==b.r9&&a.r10==b.r10&&a.r11==b.r11);
  assert((a.flags&0x8d5)==(b.flags&0x8d5)&&a.xmm==b.xmm&&a.mxcsr==b.mxcsr);++comparisons;
}
struct Test {
  Buffer image{0x1e20000}, root{0x600},context{0x100},handle{0x80},player{0x3000},modifier{0x40};
  std::array<std::uintptr_t,896> entries{};std::array<unsigned char,32> entry{};void* table=entries.data();
  std::array<unsigned char,64> destination{};
  Test(HMODULE game){
    std::memcpy(image.data+GameLayout::skillReaderRva,reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(game)+GameLayout::skillReaderRva),0xe1);
    entries.fill(reinterpret_cast<std::uintptr_t>(entry.data()));float value=150.0f;std::memcpy(entry.data()+8,&value,4);
    image.put(0x1c16348,root.address());root.put(0x540,context.address());context.put(0xb8,handle.address());handle.put(0x50,std::uintptr_t{1});handle.put(0x58,player.address());
    player.put(0x2a88,modifier.address());modifier.put(0x18,std::uintptr_t{1});modifier.put(0xc,std::int32_t{1});modifier.put(8,3.0f);
    // The original readonly constants are copied from the version-pinned DLL.
    for(auto rva:{0x192704cu,0x1926f38u,0x1927058u})std::memcpy(image.data+rva,reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(game)+rva),4);
    // Also copy all RIP-relative float constants directly from their instructions.
    for(unsigned offset=0;offset+8<0xe1;++offset){auto* p=image.data+GameLayout::skillReaderRva+offset;
      if(p[0]==0xf3&&p[1]==0x0f&&p[2]==0x10&&p[3]==0x05){std::int32_t delta=0;std::memcpy(&delta,p+4,4);auto rva=GameLayout::skillReaderRva+offset+8+delta;std::memcpy(image.data+rva,reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(game)+rva),4);}}
    FlushInstructionCache(GetCurrentProcess(),image.data,image.size);
    g_moduleBase.store(image.address());g_state.store(HookState::Running);g_active.store(true);g_requestedActive.store(true);g_stopRequested.store(false);
  }
  void* target()const{return image.data+GameLayout::skillReaderRva;}
};
int wmain(int argc,wchar_t** argv){
  assert(argc==2);auto game=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);assert(game);
  assert(validateGameIdentity(game));
  Test f(game);assert(FreeLibrary(game));assert(MH_Initialize()==MH_OK);
  const int ids[]={1,93,150,252,324,617,619,621,623,625,658,659,702,714,715,716,895};
  for(unsigned variant=0;variant<3;++variant){
    f.handle.put(0x50,variant==0?std::uintptr_t{0}:std::uintptr_t{1});f.modifier.put(0x18,variant==1?std::uintptr_t{0}:std::uintptr_t{1});
    for(int id:ids){
      Snapshot baseline{},modified{};
      SkillAbiCall(f.target(),&f.table,id,&baseline,f.destination.data(),reinterpret_cast<void*>(0xabcdef0123456789ull));
      void* trampoline=nullptr;assert(MH_CreateHook(f.target(),reinterpret_cast<void*>(&hookSkillFloat),&trampoline)==MH_OK);
      g_original[0].store(trampoline);assert(MH_EnableHook(f.target())==MH_OK);
      SkillAbiCall(f.target(),&f.table,id,&modified,f.destination.data(),reinterpret_cast<void*>(0xabcdef0123456789ull));
      compare(baseline,modified);assert(g_inFlight.load()==0&&g_callDepth==0);
      SkillSaveCaller(f.target(),&f.table,150,f.destination.data());std::uint32_t stored=0;std::memcpy(&stored,f.destination.data()+16,4);assert(stored==150);
      assert(MH_DisableHook(f.target())==MH_OK);g_original[0].store(nullptr);assert(MH_RemoveHook(f.target())==MH_OK);
    }
  }
  assert(MH_Uninitialize()==MH_OK);
  std::printf("PASS skill ABI: %u full post-state comparisons (normal/movement/health branches); exact original getter bytes with private tables; real MinHook trampoline; R10 save-style stores passed.\n",comparisons);
}
