// Version-pinned original new-grab gate and skill reader in private memory.
// Dependency leaves and objects are fixtures; gate, RNG and comparison bytes
// are copied without edits. No live game process or save is accessed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include "../../src/runtime/version_guard.hpp"
#ifdef NDEBUG
#error Grab regression requires assertions
#endif
namespace {
constexpr std::size_t kGate=0xd230a0,kGateSize=0x196,kReader=0xc58e40,kReaderSize=0xe1;
constexpr std::size_t kRandom=0x1baacb0,kScale=0x192689c,kDelay=0x1927050;
constexpr std::uint64_t kMask=(1ull<<48)-1,kInverse=0xdfe05bcb1365ull;
static_assert(((0x5deece66dull*kInverse)&kMask)==1);
struct Memory {
  unsigned char* p;std::size_t size;
  explicit Memory(std::size_t n):p(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE))),size(n){assert(p);}
  ~Memory(){assert(VirtualFree(p,0,MEM_RELEASE));}
  std::uintptr_t address()const{return reinterpret_cast<std::uintptr_t>(p);}
  template<class T>void put(std::size_t o,T v){assert(o+sizeof(v)<=size);std::memcpy(p+o,&v,sizeof(v));}
  template<class T>T get(std::size_t o)const{assert(o+sizeof(T)<=size);T v;std::memcpy(&v,p+o,sizeof(v));return v;}
  void copy(std::size_t o,const void* src,std::size_t n){assert(o+n<=size);std::memcpy(p+o,src,n);}
  template<class F>void jump(std::size_t o,F f){const unsigned char b[]={0x48,0xb8};copy(o,b,2);put(o+2,reinterpret_cast<std::uintptr_t>(f));put(o+10,std::uint16_t{0xe0ff});}
};
struct Fixture;Fixture* active=nullptr;
void* __fastcall player(void*);
float __fastcall now(void*);
bool __fastcall local(void*);
int __fastcall playerKind(void*);
bool __fastcall canContinue(void*);
bool __fastcall continuing(void*);
void* __fastcall dependency(void*);
struct Fixture {
  Memory image{0x1e20000},state{0x100},stateVtable{0x80},actor{0x3000},actorVtable{0xa00};
  Memory inhibited{0x100},leaf{0x80},leafVtable{0x80};
  Memory localOwner{0x100},globalOwner{0x100},localTable{0x20},globalTable{0x20};
  Memory localEntries{896*8},globalEntries{896*8},localRows{896*0x20},globalRows{896*0x20};
  bool useLocal=true,continuation=false;float clock=100;
  explicit Fixture(HMODULE original){
    active=this;const auto* src=reinterpret_cast<const unsigned char*>(original);
    image.copy(kGate,src+kGate,kGateSize);image.copy(kReader,src+kReader,kReaderSize);
    image.copy(kScale,src+kScale,4);image.copy(kDelay,src+kDelay,4);
    assert(image.get<float>(kScale)==1.0f/16777216.0f);
    assert(std::isfinite(image.get<float>(kDelay))&&image.get<float>(kDelay)>0);
    image.jump(0xd28ae0,&continuing);
    state.put(0,stateVtable.address());stateVtable.put(0x20,reinterpret_cast<std::uintptr_t>(&player));stateVtable.put(0x30,reinterpret_cast<std::uintptr_t>(&now));
    actor.put(0,actorVtable.address());actorVtable.put(0x9c8,reinterpret_cast<std::uintptr_t>(&local));
    actorVtable.put(0x368,reinterpret_cast<std::uintptr_t>(&playerKind));actorVtable.put(0x6f0,reinterpret_cast<std::uintptr_t>(&canContinue));
    actor.put(0xbd0,inhibited.address());actor.put(0xc10,leaf.address());leaf.put(0,leafVtable.address());leafVtable.put(0x20,reinterpret_cast<std::uintptr_t>(&dependency));
    actor.put(0xe58,localOwner.address());image.put(0x1c122c8,globalOwner.address());
    localOwner.put(0xd0,localTable.address());globalOwner.put(0xd0,globalTable.address());
    localTable.put(0,localEntries.address());globalTable.put(0,globalEntries.address());
    for(unsigned i=0;i<896;++i){localEntries.put(i*8,localRows.address()+i*0x20);globalEntries.put(i*8,globalRows.address()+i*0x20);}
    assert(std::memcmp(image.p+kGate,src+kGate,kGateSize)==0);
    assert(std::memcmp(image.p+kReader,src+kReader,kReaderSize)==0);
    assert(FlushInstructionCache(GetCurrentProcess(),image.p,image.size));reset();
  }
  void reset(){state.put(0x10,std::uint8_t{0});state.put(0xbc,0.0f);actor.put(0x50,std::uint8_t{1});actor.put(0x126c,std::uint8_t{0});actor.put(0xcfc,std::int32_t{-1});inhibited.put(0xb9,std::uint8_t{0});clock=100;continuation=false;}
  void chance(float v){localRows.put(330*0x20+8,useLocal?v:1.0f);globalRows.put(330*0x20+8,useLocal?1.0f:v);}
  bool run(std::uint64_t seed,int kind=0){image.put(kRandom,seed&kMask);return reinterpret_cast<bool(__fastcall*)(void*,void*,int)>(image.address()+kGate)(state.p,nullptr,kind);}
  bool sample(std::uint32_t value){const auto seed=(((static_cast<std::uint64_t>(value)<<24)-11)*kInverse)&kMask;const bool result=run(seed);assert((image.get<std::uint64_t>(kRandom)>>24)==value);return result;}
};
void* __fastcall player(void* p){assert(p==active->state.p);return active->actor.p;}
float __fastcall now(void* p){assert(p==active->state.p);return active->clock;}
bool __fastcall local(void* p){assert(p==active->actor.p);return active->useLocal;}
int __fastcall playerKind(void* p){assert(p==active->actor.p);return 0;}
bool __fastcall canContinue(void* p){assert(p==active->actor.p);return true;}
bool __fastcall continuing(void* p){assert(p==active->state.p);return active->continuation;}
void* __fastcall dependency(void* p){assert(p==active->leaf.p);return nullptr;}
unsigned checks=0;
void check(bool ok){assert(ok);++checks;}
}
int wmain(int argc,wchar_t** argv){
  assert(argc==3);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  const float configured=static_cast<float>(std::wcstod(argv[2],nullptr));assert(configured==0.5f);
  auto original=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);assert(original&&dying_light::runtime::validateGameIdentity(original));
  Fixture f(original);assert(FreeLibrary(original));assert(!GetModuleHandleW(L"gamedll_x64_rwdi.dll"));
  for(bool localPath:{false,true}){
    f.useLocal=localPath;f.reset();f.chance(configured);
    for(auto value:{0u,8388607u,8388608u})check(f.sample(value));
    for(auto value:{8388609u,16777215u})check(!f.sample(value));
    f.chance(1);check(f.sample(16777215u));
    // Same deterministic sample grid through original RNG instructions for
    // old/new settings. Midpoints avoid the inclusive exact-half boundary.
    unsigned oldPass=0,newPass=0;
    for(unsigned n=0;n<4096;++n){const auto value=n*4096u+2048u;f.chance(1);oldPass+=f.sample(value);f.chance(configured);newPass+=f.sample(value);}
    check(oldPass==4096&&newPass==2048);
    // Existing additive outfit effects remain additive, not a new universal
    // multiplier of every possible final chance.
    f.chance(0.4f);check(f.sample(6710886u));check(!f.sample(6710887u));
    f.chance(configured);f.actor.put(0x126c,std::uint8_t{1});check(!f.run(1));f.reset();
    f.inhibited.put(0xb9,std::uint8_t{1});check(!f.run(1));f.reset();
    f.clock=0;check(!f.run(1));f.reset();
    // Already-active state rejects or follows its original continuation path
    // before randomness; this setting must not cancel an ongoing grapple.
    f.state.put(0x10,std::uint8_t{1});check(!f.run(1));
    f.continuation=true;check(f.run(1));f.reset();
    std::printf("PASS grab gate local=%u old_allowed=%u new_allowed=%u sample_count=4096 chance=%.2f\n",localPath?1u:0u,oldPass,newPass,configured);
  }
  std::printf("PASS native grab checks=%u original_gate_and_reader=1 local_and_global=1 boundary_and_state_guards=1 game_started=0\n",checks);
  return 0;
}
