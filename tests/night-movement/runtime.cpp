#include "../../src/runtime/game_hooks.cpp"
#include <cassert>
#include <cstdio>
#include <functional>
#include <limits>
#include <vector>
#ifdef NDEBUG
#error Movement tests require assertions
#endif
using namespace dying_light::runtime;
namespace {
unsigned checks = 0, skillCalls = 0, selectorCalls = 0;
void check(bool ok, const char* message) {
  if (!ok) std::fprintf(stderr, "movement assertion %u: %s\n", checks + 1, message);
  assert(ok); ++checks;
}
struct Block {
  std::uint8_t* data;
  std::size_t size;
  explicit Block(std::size_t length) : data(static_cast<std::uint8_t*>(VirtualAlloc(
      nullptr, length, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))), size(length) { assert(data); }
  ~Block() { VirtualFree(data, 0, MEM_RELEASE); }
  std::uintptr_t at() const { return reinterpret_cast<std::uintptr_t>(data); }
  template<class T> void put(std::size_t offset, T value) { assert(offset + sizeof(T) <= size); std::memcpy(data + offset, &value, sizeof(value)); }
  void bytes(std::size_t offset, const void* bytes, std::size_t length) { assert(offset + length <= size); std::memcpy(data + offset, bytes, length); FlushInstructionCache(GetCurrentProcess(), data + offset, length); }
  void code(std::size_t offset, std::initializer_list<std::uint8_t> bytes) { this->bytes(offset, bytes.begin(), bytes.size()); }
  template<class F> void jump(std::size_t offset, F function) {
    const std::uint8_t opcode[]{0xff,0x25,0,0,0,0}; bytes(offset,opcode,sizeof(opcode));
    put(offset + 6, reinterpret_cast<std::uintptr_t>(function));
  }
};
struct Fixture;
Fixture* fixture = nullptr;
std::function<void()> skillMutation, selectorMutation;
float nativeValue = 6.0f;
float __fastcall nativeSkill(void*, std::int32_t) { ++skillCalls; if(skillMutation)skillMutation(); return nativeValue; }
void __fastcall nativeSelector(void*, void*, float*, float*);
extern "C" void MovementTestSprint(void*, void*, float, float*);
extern "C" void MovementTestSprintReplay();
extern "C" std::uint64_t MovementTestState[32];
extern "C" { std::uint64_t MovementTestState[32]{}; }
struct Fixture {
  Block image{0x1e20000}, root{0x600}, context{0x100}, handle{0x80}, player{0x3000};
  Block skills{0x100}, table{8}, entries{896 * 8}, entry{0x20};
  Block globalSkills{0x100}, globalTable{8}, globalEntries{896 * 8}, globalEntry{0x20};
  Block world{0x100}, otherWorld{0x100}, controller{0x500}, foreign{0x500}, duck{0x40}, aiming{0x100};
  using PropertyCall = void (__fastcall*)(void*, std::int32_t, float*);
  using SelectorCall = void (__fastcall*)(void*, void*, float*, float*);
  std::int32_t id = 621;
  bool sprint = false, global = false, useBridge = true;
  Fixture() {
    fixture = this;
    std::size_t count = 0; const auto guards = nativeInstructionGuards(count);
    for(std::size_t i=0;i<count;++i)image.bytes(guards[i].rva,guards[i].bytes,guards[i].length);
    image.put(GameLayout::localRootRva,root.at());root.put(0x540,context.at());context.put(0xb8,handle.at());
    handle.put(0x50,std::uintptr_t{1});handle.put(0x58,player.at());player.put(0,image.at()+GameLayout::playerVtableRva);
    skills.put(0,image.at()+0x1720000);globalSkills.put(0,image.at()+0x1720000);
    player.put(0xe58,skills.at());skills.put(0xd0,table.at());table.put(0,entries.at());
    image.put(0x1c122c8,globalSkills.at());globalSkills.put(0xd0,globalTable.at());globalTable.put(0,globalEntries.at());
    for(unsigned i=1;i<896;++i){entries.put(i*8,entry.at());globalEntries.put(i*8,globalEntry.at());}
    entry.put(8,6.0f);globalEntry.put(8,6.0f);
    image.put(NightBinding{}.globalPointerRva,world.at());world.put(0,image.at()+NightBinding{}.expectedVtableRva);
    world.put(0x90,std::uint32_t{6});otherWorld.put(0,image.at()+NightBinding{}.expectedVtableRva);otherWorld.put(0x90,std::uint32_t{6});
    controller.put(0,image.at()+GameLayout::movementVtableRva);controller.put(8,player.at());controller.put(0x10,std::uint8_t{1});
    foreign.put(0,image.at()+GameLayout::movementVtableRva);foreign.put(8,std::uintptr_t{1});foreign.put(0x10,std::uint8_t{1});
    image.put(GameLayout::movementVtableRva+0x20,image.at()+0x144470);
    player.put(0x900,image.at()+0x1701ce8);image.put(0x1701ce8+0x58,image.at()+0xb37020);player.put(0x910,std::uint32_t{0});
    player.put(0x13c8,duck.at());duck.put(0,image.at()+0x1729488);duck.put(8,player.at());
    player.put(0xc18,aiming.at());
    image.jump(GameLayout::skillReaderRva,&hookSkillFloat);image.jump(GameLayout::movementSelectorRva,&hookMovementSelector);
    // Actual CALL bytes and return addresses; the surrounding code is a private ABI harness.
    std::memset(image.data+0xd48660,0x90,0x29);
    image.code(0xd48660,{0x56,0x48,0x83,0xec,0x60,0xf3,0x44,0x0f,0x7f,0x5c,0x24,0x20,0x48,0x8b,0xf1});
    image.code(0xd48698,{0xf3,0x44,0x0f,0x6f,0x5c,0x24,0x20,0x48,0x83,0xc4,0x60,0x5e,0xc3});
    std::memset(image.data+0xd49920,0x90,0x22);
    image.code(0xd49920,{0x41,0x57,0x48,0x83,0xec,0x20,0x4d,0x8b,0xf8,0x48,0x8b,0xc1,0xe9,0x16,0,0,0});
    image.code(0xd49958,{0x48,0x83,0xc4,0x20,0x41,0x5f,0xc3});
    std::memset(image.data+0xd493a0,0x90,0x2d);
    image.code(0xd493a0,{0x41,0x57,0x48,0x83,0xec,0x20,0x4d,0x8b,0xf8});
    image.code(0xd493e3,{0x48,0x83,0xc4,0x20,0x41,0x5f,0xc3});
    reset();
  }
  void reset() {
    g_movement={};g_moduleBase.store(image.at());g_state.store(HookState::Running);
    g_active.store(true);g_requestedActive.store(true);g_stopRequested.store(false);
    g_original[0].store(reinterpret_cast<void*>(&nativeSkill));g_original[kMovementIndex].store(reinterpret_cast<void*>(&nativeSelector));
    DyingLightMovementSprintContinue=reinterpret_cast<void*>(&MovementTestSprintReplay);
    skillMutation={};selectorMutation={};nativeValue=6.0f;skillCalls=selectorCalls=0;
    world.put(0x90,std::uint32_t{6});image.put(NightBinding{}.globalPointerRva,world.at());
    handle.put(0x50,std::uintptr_t{1});handle.put(0x58,player.at());
    controller.put(8,player.at());controller.put(0x10,std::uint8_t{1});player.put(0x910,std::uint32_t{0});
    entry.put(8,6.0f);globalEntry.put(8,6.0f);id=621;sprint=false;global=false;useBridge=true;
    player.put(0xe58,skills.at());selectGlobal(false);
    player.put(0x50,std::uint8_t{1});duck.put(0x10,-1.0f);duck.put(0x24,std::uint8_t{0});aiming.put(0x10,std::uint8_t{0});
  }
  void selectGlobal(bool selected) {
    global=selected;image.put(GameLayout::playerVtableRva+0x9c8,image.at()+0x84840);
    if(selected)image.code(0x84840,{0x32,0xc0,0xc3});else image.code(0x84840,{0xb0,0x01,0xc3});
  }
  float run(void* owner=nullptr) {
    float maximum=-1.0f, minimum=-1.0f;
    reinterpret_cast<SelectorCall>(image.at()+0xd48660)(owner?owner:reinterpret_cast<void*>(controller.at()),this,&maximum,&minimum);
    check(minimum==0.5f,"minimum native speed remains unchanged");
    check(g_callDepth==0 && g_inFlight.load()==0 && !g_movement.eligible,"no retained frame or in-flight scope");
    return maximum;
  }
};
void __fastcall nativeSelector(void* controller,void* direction,float* maximum,float* minimum) {
  ++selectorCalls;check(direction==fixture,"direction argument preserved");*minimum=0.5f;
  if(selectorMutation)selectorMutation();
  if(fixture->sprint) {
    void* entry=reinterpret_cast<void*>(fixture->global?fixture->globalEntry.at():fixture->entry.at());
    if(fixture->useBridge)MovementTestSprint(controller,entry,nativeValue,maximum);
    else *maximum=adjustMovementSprint(controller,entry,nativeValue);
  } else {
    auto call=reinterpret_cast<Fixture::PropertyCall>(fixture->image.at()+(fixture->id==623?0xd493a0:0xd49920));
    call(reinterpret_cast<void*>(fixture->global?fixture->globalSkills.at():fixture->skills.at()),fixture->id,maximum);
  }
}
bool same(float a,float b){std::uint32_t x=0,y=0;std::memcpy(&x,&a,4);std::memcpy(&y,&b,4);return x==y;}
}
int main() {
  Fixture f;
  for(auto id:{619,621,623,625})for(auto phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u})for(bool global:{false,true}){
    f.reset();f.id=id;f.sprint=id==625;f.selectGlobal(global);f.world.put(0x90,phase);
    const bool night=(phase==0)||(phase>=2&&phase<=7);
    const auto value=f.run();check(value==(night?9.0f:6.0f),"four requested movements / all native phases / local-global table");
    check(selectorCalls==1 && skillCalls==(f.sprint?0u:1u),"native selector/getter exactly once");
  }
  for(auto id:{619,621,623,625}) {
    f.reset();f.id=id;f.sprint=id==625;f.selectGlobal(true);f.player.put(0xe58,std::uintptr_t{0});
    check(f.run()==9.0f,"live regression: flag50=1 false leaf global valid local state NULL");
    check(selectorCalls==1,"missing local does not repeat native selector");
    f.world.put(0x90,std::uint32_t{1});check(f.run()==6.0f,"global-only Day preserves native value");
    f.world.put(0x90,std::uint32_t{6});f.image.code(0x84840,{0x90,0x90,0xc3});
    check(f.run()==6.0f,"unknown predicate never guesses a global fallback");
    f.selectGlobal(true);selectorMutation=[&]{f.selectGlobal(false);};
    check(f.run()==6.0f,"selector transition inside native evaluation invalidates snapshot");
  }
  for(auto id:{617,618,620,622,624,626,629,633,634,638,640,642,644,646,648,650,652,654,656,658,668,678,679,890}){
    f.reset();f.id=id;check(f.run()==6.0f,"all other properties unchanged at shared caller");
  }
  for(bool sprint:{false,true}) {
    for(unsigned fault=0;fault<12;++fault){
      f.reset();f.sprint=sprint;
      switch(fault){
        case 0:setHooksActive(false);break;
        case 1:f.handle.put(0x50,std::uintptr_t{0});break;
        case 2:f.controller.put(8,f.foreign.at());break;
        case 3:f.controller.put(0x10,std::uint8_t{0});break;
        case 4:f.player.put(0x910,std::uint32_t{1});break;
        case 5:f.entry.put(8,std::numeric_limits<float>::quiet_NaN());break;
        case 6:f.image.put(NightBinding{}.globalPointerRva,std::uintptr_t{0});break;
        case 7:g_state.store(HookState::Stopping);break;
        case 8:g_stopRequested.store(true);break;
        case 9:f.duck.put(0x10,0.5f);break;
        case 10:f.player.put(0x50,std::uint8_t{0});f.duck.put(0x24,std::uint8_t{1});break;
        default:f.aiming.put(0x10,std::uint8_t{1});break;
      }
      check(f.run()==6.0f,"invalid/inactive/nonlocal/carry state retains native speed");
    }
    f.reset();f.sprint=sprint;check(f.run(reinterpret_cast<void*>(f.foreign.at()))==6.0f,"foreign controller not affected");
    for(unsigned change=0;change<5;++change){
      f.reset();f.sprint=sprint;
      selectorMutation=[&]{switch(change){
        case 0:f.world.put(0x90,std::uint32_t{1});break;
        case 1:f.image.put(NightBinding{}.globalPointerRva,f.otherWorld.at());break;
        case 2:resetHookGeneration(g_generation.load()+1);break;
        case 3:setHooksActive(false);setHooksActive(true);break;
        default:f.handle.put(0x58,f.foreign.at());break;
      }};
      check(f.run()==6.0f,"lifecycle mutation within native selector fails original");
    }
    for(float value:{0.0f,-2.0f,std::numeric_limits<float>::max(),std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
      f.reset();f.sprint=sprint;nativeValue=value;check(same(f.run(),value),"zero negative nonfinite overflow returns native bits");
    }
    f.reset();f.sprint=sprint;
    for(unsigned repeat=0;repeat<64;++repeat){f.world.put(0x90,std::uint32_t{6});check(f.run()==9.0f,"repeated Night never compounds");f.world.put(0x90,std::uint32_t{1});check(f.run()==6.0f,"Day restores immediately");}
  }
  f.reset();skillMutation=[&]{f.world.put(0x90,std::uint32_t{1});};check(f.run()==6.0f,"getter changing phase returns native result");
  for(bool sprint:{false,true}) {
    f.reset();f.sprint=sprint;nativeValue=4.5f;check(f.run()==6.75f,"original temporary speed modifier retained once");
    check(*reinterpret_cast<float*>(f.entry.at()+8)==6.0f,"original property storage never written");
    f.reset();f.sprint=sprint;selectorMutation=[&]{f.player.put(0x910,std::uint32_t{1});};check(f.run()==6.0f,"carry begins during selector disables multiplier");
  }
  for(auto guard:{NativeGuardSite::MovementCaller,NativeGuardSite::MovementStrafe,NativeGuardSite::MovementForwardBackward,NativeGuardSite::MovementSprintSource}){
    f.reset();std::size_t count=0;const auto guards=nativeInstructionGuards(count);
    for(std::size_t i=0;i<count;++i)if(guards[i].site==guard){
      f.id=guard==NativeGuardSite::MovementStrafe?623:621;f.sprint=guard==NativeGuardSite::MovementSprintSource;
      // Corrupt bytes before the executed call window, keeping the synthetic caller safe.
      const auto offset=guards[i].rva;
      const auto saved=f.image.data[offset];
      if(guard==NativeGuardSite::MovementCaller){
        // Invalid selector provenance is tested without executing the corrupt caller.
        f.image.data[offset]^=1;CallScope call;
        check(!movementFrame(f.controller.at(),f.image.at()+GameLayout::movementCallerReturnRva,f.image.at()).eligible,"changed caller signature rejected");
      }else{
        f.image.data[offset]^=1;CallScope call;MovementScope frame(movementFrame(f.controller.at(),f.image.at()+GameLayout::movementCallerReturnRva,f.image.at()));
        const auto value=f.sprint?adjustMovementSprint(reinterpret_cast<void*>(f.controller.at()),reinterpret_cast<void*>(f.entry.at()),6.0f):adjustMovementSkill(reinterpret_cast<void*>(f.table.at()),f.id,f.image.at()+(f.id==623?GameLayout::movementStrafeReturnRva:GameLayout::movementForwardBackwardReturnRva),6.0f,f.image.at());
        check(value==6.0f,"changed movement consumer signature rejected");
      }
      f.image.data[offset]=saved;
    }
  }
  f.reset();f.sprint=true;f.selectGlobal(true);check(f.run(reinterpret_cast<void*>(f.foreign.at()))==6.0f,"shared global table never admits foreign controller");
  f.reset();f.sprint=true;selectorMutation=[&]{f.entries.put(625*8,f.globalEntry.at());};check(f.run()==6.0f,"inline sprint requires actual property entry identity");f.entries.put(625*8,f.entry.at());
  f.reset();check(hookSkillFloat(reinterpret_cast<void*>(f.table.at()),621)==6.0f,"unattributed caller unchanged");
  f.reset();float maximum=0,minimum=0;hookMovementSelector(reinterpret_cast<void*>(f.controller.at()),&f,&maximum,&minimum);check(maximum==6.0f,"unknown selector caller cannot seed frame");
  f.reset();bool nested=false;selectorMutation=[&]{if(!nested){nested=true;float a=0,b=0;hookMovementSelector(reinterpret_cast<void*>(f.foreign.at()),&f,&a,&b);check(a==6.0f,"nested foreign selector cannot borrow parent");}};check(f.run()==9.0f,"parent frame restored after nested selector");
  f.reset();f.sprint=true;check(f.run()==9.0f,"real sprint bridge modifies only output low float");
  // ASM harness records volatile state after production stub and original MOVSS replay.
  check(MovementTestState[0]==0x123456789abcdef0ull && MovementTestState[1]==0x23456789abcdef01ull,"sprint bridge RAX/RCX preserved");
  check(MovementTestState[2]==f.entry.at() && MovementTestState[3]==0x3456789abcdef012ull,"sprint bridge RDX/R8 preserved");
  check(MovementTestState[4]==0x456789abcdef0123ull && MovementTestState[5]==0x56789abcdef01234ull && MovementTestState[6]==0x6789abcdef012345ull,"sprint bridge R9/R10/R11 preserved");
  check((MovementTestState[7]&0x8d5)==0x44,"sprint bridge arithmetic flags preserved");
  for(unsigned i=1;i<=5;++i)check(MovementTestState[8+i*2]==0xffffffffffffffffull && MovementTestState[9+i*2]==0xffffffffffffffffull,"sprint bridge XMM1..5 preserved");
  check((MovementTestState[8]>>32)==0xffffffffu && MovementTestState[9]==0xffffffffffffffffull,"sprint bridge XMM0 upper lanes preserved");
  std::printf("Night movement production entry/inline sprint regression passed: %u assertions; no game code executed.\n",checks);
  return 0;
}
