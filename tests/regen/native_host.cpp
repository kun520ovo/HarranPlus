// Execute the version-pinned original regeneration routine with private objects.
// Only dependencies are fixture leaves; the gate/rate/clamp instructions remain
// byte-identical. This never loads game imports, starts the game, or reads saves.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cstring>
#include "../../src/runtime/version_guard.hpp"
#ifdef NDEBUG
#error Native regeneration regression requires assertions
#endif

namespace {
constexpr std::uintptr_t kRegen = 0xbc0bc0, kReader = 0xc58e40;
constexpr std::size_t kRegenSize = 0x37d, kReaderSize = 0xe1;
struct Memory {
  unsigned char* bytes;
  std::size_t size;
  explicit Memory(std::size_t n) : bytes(static_cast<unsigned char*>(VirtualAlloc(
      nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE))),size(n) { assert(bytes); }
  ~Memory() { assert(VirtualFree(bytes,0,MEM_RELEASE)); }
  std::uintptr_t address() const { return reinterpret_cast<std::uintptr_t>(bytes); }
  template<class T> void put(std::size_t offset,T value) {
    assert(offset+sizeof(T)<=size);std::memcpy(bytes+offset,&value,sizeof(value));
  }
  template<class T> T get(std::size_t offset) const {
    assert(offset+sizeof(T)<=size);T value{};std::memcpy(&value,bytes+offset,sizeof(value));return value;
  }
  void copy(std::size_t offset,const void* source,std::size_t n) {
    assert(offset+n<=size);std::memcpy(bytes+offset,source,n);
  }
  void jump(std::size_t rva,std::uintptr_t destination) {
    // Absolute tail jump, private fixture dependency only.
    const unsigned char op[]={0x48,0xb8};copy(rva,op,2);put(rva+2,destination);
    put(rva+10,std::uint16_t{0xe0ff});
  }
};
struct Fixture;
Fixture* active = nullptr;
bool __fastcall dead(void* player);
bool __fastcall localTable(void* player);
float __fastcall maximum(void* player,int selector);
float __fastcall health(void* player);
void* __fastcall noItem(void*,int);
void __fastcall storeHealth(void* variable,float hp,int context);
float __fastcall delta(void* igs);
void* __fastcall preset();
void* __fastcall noLevel(void*);

struct Fixture {
  Memory image{0x1e20000},player{0x3000},vtable{0xa00},setter{0x40};
  Memory special{0x80},wounded{0x80},inhibited{0x80},specialActor{0x80};
  Memory skillOwner{0x100},skillTable{0x20},skillEntries{896*8},skillRows{896*0x20};
  Memory difficulty{0x380},level{0x1400},mode{0x280};
  float maxHp=200,dt=0.05f,totalAdded=0;
  bool useLocal=true,forceDead=false;
  unsigned stores=0;
  explicit Fixture(HMODULE original,float delaySeconds,float cap,float time,float timeMul,float factor) {
    active=this;const auto* input=reinterpret_cast<const unsigned char*>(original);
    image.copy(kRegen,input+kRegen,kRegenSize);
    image.copy(kReader,input+kReader,kReaderSize);
    for (auto rva:{0x1927b24u,0x192731cu,0x192704cu,0x1926f38u,0x1927058u})
      image.copy(rva,input+rva,4);
    assert(image.get<float>(0x1927b24)==-1.0f);
    image.jump(0x429480,reinterpret_cast<std::uintptr_t>(&preset));
    image.put(0x137ac70,reinterpret_cast<std::uintptr_t>(&delta));
    image.put(0x137b220,reinterpret_cast<std::uintptr_t>(&noLevel));
    vtable.put(0x128,reinterpret_cast<std::uintptr_t>(&dead));
    vtable.put(0x148,reinterpret_cast<std::uintptr_t>(&maximum));
    vtable.put(0x638,reinterpret_cast<std::uintptr_t>(&health));
    vtable.put(0x798,reinterpret_cast<std::uintptr_t>(&noItem));
    vtable.put(0x9c8,reinterpret_cast<std::uintptr_t>(&localTable));
    setter.put(0x20,reinterpret_cast<std::uintptr_t>(&storeHealth));
    player.put(0,vtable.address());player.put(0x50,std::uint8_t{1});
    player.put(0x8f8,setter.address());player.put(0x1390,special.address());
    player.put(0xbf8,wounded.address());player.put(0xbb8,inhibited.address());
    player.put(0xcb8,specialActor.address());
    player.put(0xe58,skillOwner.address());image.put(0x1c122c8,skillOwner.address());
    skillOwner.put(0xd0,skillTable.address());skillTable.put(0,skillEntries.address());
    for (unsigned id=0;id<896;++id) skillEntries.put(id*8,skillRows.address()+id*0x20);
    setSkill(711,0);setSkill(712,-2);setSkill(713,delaySeconds);setSkill(714,cap);
    setSkill(715,time);setSkill(716,timeMul);difficulty.put(0xc,factor);
    assert(std::memcmp(image.bytes+kRegen,input+kRegen,kRegenSize)==0);
    assert(std::memcmp(image.bytes+kReader,input+kReader,kReaderSize)==0);
    assert(FlushInstructionCache(GetCurrentProcess(),image.bytes,image.size));
    reset();
  }
  void setSkill(unsigned id,float value) {skillRows.put(id*0x20+8,value);}
  void reset(float hp=100.0f) {
    player.put(0x125c,hp);player.put(0xb68,0.0f);player.put(0x50,std::uint8_t{1});
    special.put(0x44,std::int32_t{0});wounded.put(0x10,std::uint8_t{0});
    inhibited.put(0x10,std::uint8_t{0});specialActor.put(0x10,std::uint8_t{0});
    stores=0;totalAdded=0;forceDead=false;dt=0.05f;maxHp=200;
  }
  float hp() const {return player.get<float>(0x125c);}
  void run(float sinceDamage) {
    player.put(0xb68,sinceDamage);
    reinterpret_cast<void(__fastcall*)(void*)>(image.address()+kRegen)(player.bytes);
  }
};
void actor(void* p) {assert(active&&p==active->player.bytes);}
bool __fastcall dead(void* p) {actor(p);return active->forceDead||active->hp()<=0;}
bool __fastcall localTable(void* p) {actor(p);return active->useLocal;}
float __fastcall maximum(void* p,int selector) {actor(p);assert(selector==-1);return active->maxHp;}
float __fastcall health(void* p) {actor(p);return active->hp();}
void* __fastcall noItem(void* p,int index) {actor(p);assert(index==0);return nullptr;}
void __fastcall storeHealth(void* variable,float hp,int context) {
  assert(active&&variable==active->player.bytes+0x8f8&&context==0&&std::isfinite(hp));
  // Preserve the original routine's own subsequent cap clamp; count net change.
  active->totalAdded+=hp-active->hp();active->player.put(0x125c,hp);++active->stores;
}
float __fastcall delta(void* igs) {assert(igs==active->player.bytes+0x28);return active->dt;}
void* __fastcall preset() {return active->difficulty.bytes;}
void* __fastcall noLevel(void* igs) {
  assert(igs==active->player.bytes+0x28);
  return active->special.get<int>(0x44)>0 ? active->level.bytes : nullptr;
}
unsigned checks=0;
void expectNear(float observed,float expected) {
  if(std::abs(observed-expected)>0.002f)std::fprintf(stderr,"expected %.6f got %.6f\n",expected,observed);
  assert(std::isfinite(observed)&&std::abs(observed-expected)<=0.002f);++checks;
}
}

int wmain(int argc,wchar_t** argv) {
  assert(argc==7);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
  const float delayValue=static_cast<float>(std::wcstod(argv[2],nullptr));
  const float cap=static_cast<float>(std::wcstod(argv[3],nullptr));
  const float time=static_cast<float>(std::wcstod(argv[4],nullptr));
  const float mul=static_cast<float>(std::wcstod(argv[5],nullptr));
  const float factor=static_cast<float>(std::wcstod(argv[6],nullptr));
  assert((delayValue==-1||delayValue==0||delayValue==1)&&cap==-1&&
         (time==6.66666667f||time==5||time==10)&&mul==1&&factor==1);
  const auto expected=[time](float fifteen,float twenty,float ten){
    return time==6.66666667f?fifteen:time==5?twenty:ten;
  };
  HMODULE original=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  assert(original&&dying_light::runtime::validateGameIdentity(original));
  Fixture f(original,delayValue,cap,time,mul,factor);assert(FreeLibrary(original));
  assert(GetModuleHandleW(L"gamedll_x64_rwdi.dll")==nullptr);
  for(bool local:{true,false}) {
    f.useLocal=local;
    f.reset();f.run(0);expectNear(f.hp(),delayValue<0?expected(101.5f,102,101):100);
    f.reset();f.run(0.05f);expectNear(f.hp(),delayValue<0.05f?expected(101.5f,102,101):100);
    f.reset();f.run(2.0f);expectNear(f.hp(),expected(101.5f,102,101));
    // Every frame takes 0.5 HP and resets timeSinceDamage to zero.
    f.reset();for(unsigned i=0;i<20;++i){f.player.put(0x125c,f.hp()-0.5f);f.run(0);}
    expectNear(f.hp(),delayValue<0?expected(120,130,110):90);
    expectNear(f.totalAdded,delayValue<0?expected(30,40,20):0);
    // Repeated hits at 0.25s: rate does not become proportional to hit count.
    f.reset();for(unsigned i=0;i<20;++i){if(i%5==0)f.player.put(0x125c,f.hp()-2.5f);f.run((i%5)*0.05f);}
    expectNear(f.hp(),delayValue<0?expected(120,130,110):delayValue==0?expected(114,122,106):90);
    f.reset();for(unsigned i=0;i<200;++i)f.run(2.0f);expectNear(f.hp(),200);
    f.reset(199.75f);f.run(2.0f);expectNear(f.hp(),200);
    f.reset(200);f.run(2.0f);expectNear(f.hp(),200);
    f.reset(0);f.run(2.0f);expectNear(f.hp(),0);assert(f.stores==0);
    f.reset(50);f.forceDead=true;f.run(2.0f);expectNear(f.hp(),50);assert(f.stores==0);
    f.reset();f.dt=0;f.run(2.0f);expectNear(f.hp(),100);
    f.reset();f.inhibited.put(0x10,std::uint8_t{1});f.run(2.0f);expectNear(f.hp(),100);
    f.reset();f.player.put(0x50,std::uint8_t{0});f.run(2.0f);expectNear(f.hp(),100);assert(f.stores==0);
    f.reset();f.maxHp=100;f.player.put(0x125c,50.0f);f.run(2.0f);expectNear(f.hp(),expected(50.75f,51,50.5f));
    // The same one-second interval must heal the same amount at different
    // update sizes.150 max HP gives22.5HP/s in the new configuration.
    for(unsigned updates:{10u,20u,60u,120u}){
      f.reset(50);f.maxHp=150;f.dt=1.0f/static_cast<float>(updates);
      for(unsigned n=0;n<updates;++n)f.run(2.0f);
      expectNear(f.hp(),expected(72.5f,80,65));
      expectNear(f.totalAdded,expected(22.5f,30,15));
    }
    f.reset(90);f.maxHp=150;f.dt=0.05f;
    for(unsigned n=0;n<40;++n)f.run(2.0f);
    expectNear(f.hp(),expected(135,150,120));
    // 90/150 reaches full at 8/3 seconds with15-percent regeneration.
    f.reset(90);f.maxHp=150;f.dt=1.0f/30.0f;
    for(unsigned n=0;n<79;++n)f.run(2.0f);
    expectNear(f.hp(),expected(149.25f,150,129.5f));
    f.run(2.0f);expectNear(f.hp(),expected(150,150,130));
    // Original special-mode delay supersedes skill delay. Do not bypass it.
    f.reset();f.special.put(0x44,std::int32_t{1});f.level.put(0x1338,f.mode.address());
    f.mode.put(0x40,std::int32_t{1});f.mode.put(0x240,2.0f);f.mode.put(0x23c,10.0f);
    f.run(0);expectNear(f.hp(),100);f.run(3.0f);expectNear(f.hp(),expected(101.5f,102,101));
  }
  std::printf("PASS native regeneration delay=%.1f checks=%u local_and_global=1 every_frame_reset_heals=%u rate=%.2f full_cap=1 death_preserved=1 special_mode_preserved=1 game_started=0\n",
              delayValue,checks,delayValue<0?1u:0u,expected(0.15f,0.20f,0.10f));
}
