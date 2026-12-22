#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <limits>
#include <array>
#ifndef DSH_PICKUP_SOURCE
#define DSH_PICKUP_SOURCE "../../../../src/runtime/pickup_hooks.cpp"
#endif
#include DSH_PICKUP_SOURCE
#ifdef NDEBUG
#error Assertions must remain active
#endif
using namespace dying_light::runtime;
namespace fixture {
static std::atomic<unsigned> assertions{0};
static unsigned cases = 0;
static const char* label = "startup";
void check(bool value, const char* expression, int line) {
  if (!value) { std::fprintf(stderr,"FAIL %s:%d %s\n",label,line,expression); std::fflush(stderr); }
  assert(value); ++assertions;
}
#define CHECK(v) fixture::check(static_cast<bool>(v), #v, __LINE__)
template<class F> void run(const char* name,F body) { label=name; body(); ++cases; std::printf("PASS %s\n",name); std::fflush(stdout); }
struct Seen {
  std::uintptr_t actor=0,payload=0,context=0,result=0;
  std::uint32_t origin=0,group=0,floatBits=0;
  bool inherited=false;
  unsigned update=0,consumer=0,add=0;
};
Seen seen;
std::uintptr_t opaque=0xf0e1d2c3b4a59601ull;
bool nestedUpdate=false;
void __fastcall recordingUpdate(void* object,float dt) {
  seen.actor=reinterpret_cast<std::uintptr_t>(object); std::memcpy(&seen.floatBits,&dt,4); ++seen.update;
  if (nestedUpdate) { nestedUpdate=false; hookUpdate(object,dt); }
}
void __fastcall recordingConsumer(void* actor,void* payload,const void* context) {
  seen.actor=reinterpret_cast<std::uintptr_t>(actor); seen.payload=reinterpret_cast<std::uintptr_t>(payload);
  seen.context=reinterpret_cast<std::uintptr_t>(context); ++seen.consumer;
}
std::uintptr_t __fastcall recordingAdd(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context) {
  seen.actor=reinterpret_cast<std::uintptr_t>(actor);seen.payload=reinterpret_cast<std::uintptr_t>(payload);
  seen.origin=origin;seen.inherited=flag;seen.group=group;seen.context=reinterpret_cast<std::uintptr_t>(context);++seen.add;return opaque;
}
struct Memory {
  std::uint8_t* bytes;
  std::size_t size;
  std::uintptr_t base;
  explicit Memory(std::size_t n):bytes(static_cast<std::uint8_t*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))),size(n),base(reinterpret_cast<std::uintptr_t>(bytes)) { CHECK(bytes!=nullptr); }
  ~Memory(){ CHECK(VirtualFree(bytes,0,MEM_RELEASE)!=0); }
  template<class T> void put(std::uintptr_t offset,T value){CHECK(offset+sizeof(T)<=size);std::memcpy(bytes+offset,&value,sizeof(T));}
  template<class T> T get(std::uintptr_t offset){CHECK(offset+sizeof(T)<=size);T value{};std::memcpy(&value,bytes+offset,sizeof(T));return value;}
  void copy(std::uintptr_t offset,const void* value,std::size_t count){CHECK(offset+count<=size);std::memcpy(bytes+offset,value,count);}
  void jump(std::uintptr_t offset,std::uintptr_t function){
    std::array<std::uint8_t,32> code{};code.fill(0x90);code[16]=0x48;code[17]=0xb8;std::memcpy(code.data()+18,&function,8);code[26]=0xff;code[27]=0xe0;
    copy(offset,code.data(),code.size());DWORD old=0;CHECK(VirtualProtect(bytes+(offset&~std::uintptr_t{4095}),4096,PAGE_EXECUTE_READWRITE,&old)!=0);
    CHECK(FlushInstructionCache(GetCurrentProcess(),bytes+offset,code.size())!=0);
  }
};
struct LateThread { HANDLE waiting=nullptr,resume=nullptr;std::uint32_t index=0;bool inFlight=false; };
DWORD WINAPI lateThread(void* raw) {
  auto& test=*static_cast<LateThread*>(raw);
  if (test.inFlight) {
    CallScope scope;SetEvent(test.waiting);CHECK(WaitForSingleObject(test.resume,10000)==WAIT_OBJECT_0);
    recordingConsumer(reinterpret_cast<void*>(0x1234),reinterpret_cast<void*>(0x5678),reinterpret_cast<void*>(0xabcdef));
    return 0;
  }
  SetEvent(test.waiting);CHECK(WaitForSingleObject(test.resume,10000)==WAIT_OBJECT_0);
  switch(test.index){
    case 0: hookUpdate(reinterpret_cast<void*>(0x1234),0.125f);break;
    case 1: seen.result=hookAddCore(reinterpret_cast<void*>(0x1234),reinterpret_cast<void*>(0x5678),0xf1234567u,true,0xc7654321u,reinterpret_cast<void*>(0xabcdef));break;
  }
  return 0;
}
void clearRuntime(){
  g_state.store(PickupHookState::Running);g_stopRequested.store(false);g_requestedActive.store(false);g_active.store(false);
  g_callDepth=0;g_insideTick=false;g_budget=TickBudget{};g_dispatch=nullptr;g_transaction=nullptr;
  g_consumerOverride.store(nullptr);g_useContextTemplate=NativeUseContext{};
  g_inFlight.store(0);g_gameThread.store(0);g_owned={};for(auto& x:g_original)x.store(nullptr);updateCounts();
}
void installTwo(Memory& memory){
  clearRuntime();g_base.store(memory.base);g_gamePinned.store(true);g_selfPinned.store(true);
  const std::uintptr_t callbacks[]={reinterpret_cast<std::uintptr_t>(&recordingUpdate),reinterpret_cast<std::uintptr_t>(&recordingAdd)};
  static_assert(std::size(callbacks) == kTargetCount);
  const auto init=MH_Initialize();CHECK(init==MH_OK||init==MH_ERROR_ALREADY_INITIALIZED);
  for(std::size_t i=0;i<kTargetCount;++i){memory.jump(kTargetRvas[i],callbacks[i]);void* target=reinterpret_cast<void*>(memory.base+kTargetRvas[i]);void* trampoline=nullptr;
    CHECK(MH_CreateHook(target,detour(i),&trampoline)==MH_OK);CHECK(trampoline!=nullptr);g_owned[i]=OwnedHook{target,true,false};g_original[i].store(trampoline);
    CHECK(MH_EnableHook(target)==MH_OK);g_owned[i].enabled=true;
  }updateCounts();CHECK(g_ownedCount.load()==kTargetCount&&g_enabledCount.load()==kTargetCount);
}
void lifecycle(){
  Memory memory(0xe00000);
  for(std::uint32_t index=0;index<kTargetCount;++index){run("production late detour after real RemoveHook",[&]{
    installTwo(memory);seen=Seen{};
    LateThread late;late.index=index;late.waiting=CreateEventW(nullptr,TRUE,FALSE,nullptr);late.resume=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    CHECK(late.waiting&&late.resume);HANDLE thread=CreateThread(nullptr,0,lateThread,&late,0,nullptr);CHECK(thread!=nullptr);
    CHECK(WaitForSingleObject(late.waiting,10000)==WAIT_OBJECT_0);CHECK(g_inFlight.load()==0);CHECK(stopPickupHooks());
    CHECK(g_state.load()==PickupHookState::Stopped);CHECK(g_base.load()==memory.base);CHECK(g_gamePinned.load()&&g_selfPinned.load());
    CHECK(g_ownedCount.load()==0&&g_enabledCount.load()==0);for(std::size_t i=0;i<kTargetCount;++i)CHECK(g_original[i].load()==nullptr);
    CHECK(SetEvent(late.resume)!=0);CHECK(WaitForSingleObject(thread,10000)==WAIT_OBJECT_0);CHECK(g_inFlight.load()==0);
    if(index==0){CHECK(seen.update==1&&seen.actor==0x1234);CHECK(seen.floatBits==0x3e000000u);}
    if(index==1){CHECK(seen.add==1&&seen.result==opaque&&seen.origin==0xf1234567u&&seen.inherited&&seen.group==0xc7654321u&&seen.context==0xabcdef);}
    CHECK(g_submitted.load()==0&&g_scans.load()==0);setPickupHooksActive(true);CHECK(!active());
    CloseHandle(thread);CloseHandle(late.resume);CloseHandle(late.waiting);
  });}
  run("inflight stop retains trampolines until released",[&]{
    installTwo(memory);LateThread late;late.inFlight=true;late.waiting=CreateEventW(nullptr,TRUE,FALSE,nullptr);late.resume=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE thread=CreateThread(nullptr,0,lateThread,&late,0,nullptr);CHECK(thread);CHECK(WaitForSingleObject(late.waiting,10000)==WAIT_OBJECT_0);
    CHECK(g_inFlight.load()==1);CHECK(!stopPickupHooks());CHECK(g_ownedCount.load()==kTargetCount);CHECK(g_original[1].load()!=nullptr);
    CHECK(SetEvent(late.resume)!=0);CHECK(WaitForSingleObject(thread,10000)==WAIT_OBJECT_0);CHECK(stopPickupHooks());CHECK(g_ownedCount.load()==0);
    CloseHandle(thread);CloseHandle(late.resume);CloseHandle(late.waiting);
  });
  run("nested retired Update remains transparent",[&]{seen=Seen{};nestedUpdate=true;hookUpdate(reinterpret_cast<void*>(0x9999),0.125f);CHECK(seen.update==2);CHECK(!g_insideTick&&g_callDepth==0&&g_inFlight.load()==0);});
  CHECK(MH_Uninitialize()==MH_OK);
}
LONG WINAPI exceptionReport(EXCEPTION_POINTERS* information) {
  std::fprintf(stderr,"FIXTURE_EXCEPTION code=%lx rip=%llx rsp=%llx fault=%llx case=%s\n",
    static_cast<unsigned long>(information->ExceptionRecord->ExceptionCode),
    static_cast<unsigned long long>(information->ContextRecord->Rip),
    static_cast<unsigned long long>(information->ContextRecord->Rsp),
    static_cast<unsigned long long>(information->ExceptionRecord->ExceptionInformation[1]),label);
  std::fprintf(stderr,"FIXTURE_BASE game=%llx engine=%llx exe=%llx access=%llu\n",
    static_cast<unsigned long long>(g_base.load()),static_cast<unsigned long long>(g_engine.load()),
    static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr))),
    static_cast<unsigned long long>(information->ExceptionRecord->ExceptionInformation[0]));
  std::array<std::uint8_t,16> instruction{};
  if(readSelfMemory(nullptr,information->ContextRecord->Rip,instruction.data(),instruction.size())) {
    std::fprintf(stderr,"FAULT_BYTES ");for(auto value:instruction)std::fprintf(stderr,"%02x",value);std::fprintf(stderr,"\n");
  }
  std::array<std::uintptr_t,8> stack{};
  if(readSelfMemory(nullptr,information->ContextRecord->Rsp,stack.data(),stack.size()*sizeof(std::uintptr_t))) {
    std::fprintf(stderr,"FAULT_STACK ");for(auto value:stack)std::fprintf(stderr,"%llx ",static_cast<unsigned long long>(value));std::fprintf(stderr,"\n");
  }
  std::fflush(stderr);return EXCEPTION_EXECUTE_HANDLER;
}
struct World;
World* world=nullptr;
void resetTargetHistory() {
  for (auto& entry : g_history) {
    pickup_identity::detach(g_base.load(), entry.observer);
    entry = EntityRecord{};
  }
  g_historyIdentity = Lease{};
  g_historyCount = g_activeBoxCount = g_historyCursor = 0;
  ++g_historyEpoch;
}
struct World {
  Memory game{0x1e00000},engine{0x300000};
  std::uintptr_t player=0,controller=0,level=0,target=0,aggregate=0,money=0,repair=0,state=0,net=0,manager=0,mainPayload=0,bonusPayload=0;
  Lease lease;
  unsigned leafCalls=0,fixtureAdds=0,fixtureGenerators=0,fixtureConsumers=0;
  bool partial=false,refuseAdd=false,disableDuring=false,skipMain=false;
  std::uint32_t selected=0x20000u;
  std::int32_t bonusCount=150;
  std::array<std::uintptr_t,8> descriptors{};
  std::array<std::uint8_t,40> context{};
  std::array<std::int32_t,3> order{0,8,3};
  std::array<std::uint32_t,6> itemIds{};
  std::uintptr_t arena=0x60000;
  std::uintptr_t allocate(std::size_t n){auto offset=arena;arena=(arena+n+15)&~std::uintptr_t{15};CHECK(arena<0x100000);return game.base+offset;}
  template<class T> void field(std::uintptr_t address,std::uintptr_t offset,T value){game.put(address-game.base+offset,value);}
  template<class T> T field(std::uintptr_t address,std::uintptr_t offset){return game.get<T>(address-game.base+offset);}
  std::uintptr_t string(const char* name){auto a=allocate(std::strlen(name)+1);game.copy(a-game.base,name,std::strlen(name)+1);return a;}
  void named(std::uintptr_t at,const char* name){field(at,0,string(name));field(at,8,static_cast<std::uint32_t>(std::strlen(name)+1));field(at,12,static_cast<std::uint32_t>(std::strlen(name)+1));}
  std::uintptr_t descriptor(std::size_t index,std::uintptr_t table,std::int32_t type,std::int32_t category,std::int32_t maximum,const char* name){
    auto a=allocate(0x800);field(a,0,game.base+table);named(a+0x18,name);field(a,0x58,static_cast<std::uint32_t>(0x20000u+index));field(a,0x78,static_cast<std::uint32_t>((type<<8)|(category&255)));field(a,0x164,maximum);descriptors[index]=a;return a;
  }
  void sitem(std::uintptr_t a,std::uintptr_t desc,std::int32_t amount){field(a,0,amount);field(a,0x18,game.base+0x1563750);field(a,0x20,desc);}
  World();
  ~World(){resetTargetHistory();g_insideTick=false;g_active.store(false);g_requestedActive.store(false);g_stopRequested.store(true);g_state.store(PickupHookState::Stopped);g_transaction=nullptr;g_consumerOverride.store(nullptr);for(auto& o:g_original)o.store(nullptr);world=nullptr;}
};
void* __fastcall fixtureLevel(void* igs){auto p=reinterpret_cast<std::uintptr_t>(igs);std::uintptr_t a=0,b=0,c=0;++world->leafCalls;CHECK(readField(p,0x20,a)&&readField(a,0x48,b)&&readField(b,0xa8,c));return reinterpret_cast<void*>(c);}
std::uint64_t __fastcall fixtureNetId(void* igs) {
  std::uintptr_t owner=0,network=0;std::uint64_t id=0;
  CHECK(readField(reinterpret_cast<std::uintptr_t>(igs),0x20,owner)&&readField(owner,0x78,network)&&readField(network,8,id));
  ++world->leafCalls;return id;
}
void* __fastcall fixtureFind(void* level,std::uint64_t id,std::uint8_t kind){CHECK(reinterpret_cast<std::uintptr_t>(level)==world->level&&id==0x123456789ull&&kind==0xff);++world->leafCalls;return reinterpret_cast<void*>(world->target+0x28);}
void* __fastcall fixtureFindLocal(void* level,std::int32_t id){
  CHECK(reinterpret_cast<std::uintptr_t>(level)==world->level);
  std::uintptr_t owner=0;std::int32_t localId=0;
  CHECK(readField(world->target,0x48,owner)&&readField(owner,0x50,localId));
  ++world->leafCalls;return id==localId?reinterpret_cast<void*>(world->target+0x28):nullptr;
}
float __fastcall fixtureSkill(void* data,std::int32_t id){std::uintptr_t entries=0,row=0;float value=0;CHECK(readField(reinterpret_cast<std::uintptr_t>(data),0,entries)&&readField(entries,static_cast<std::uintptr_t>(id)*8,row)&&readField(row,8,value));++world->leafCalls;return value;}
float* __fastcall fixturePosition(void* object,float* output){CHECK(object&&output);++world->leafCalls;output[0]=0;output[1]=0;output[2]=0;return output;}
std::uintptr_t __fastcall fixtureAdd(void* actor,void* payload,std::uint32_t origin,bool inherited,std::uint32_t group,void*){
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player&&origin==2&&!inherited&&group==0);auto a=reinterpret_cast<std::uintptr_t>(payload);std::uintptr_t desc=0;std::int32_t count=0;CHECK(readField(a,0x20,desc)&&readField(a,0,count));
  std::uint32_t packed=0;CHECK(readField(desc,0x78,packed));const auto category=static_cast<std::int32_t>(packed&255u);++world->fixtureAdds;
  if(world->refuseAdd)return 0;
  if(category==11||category==1){auto wallet=category==11?world->repair:world->money;auto balance=world->field<std::int32_t>(wallet,0x40);const auto accepted=world->partial&&world->fixtureAdds==1?count-1:count;CHECK(accepted>=0&&static_cast<std::int64_t>(balance)+accepted<=std::numeric_limits<std::int32_t>::max());world->field(wallet,0x40,balance+accepted);return 0;}
  CHECK(false);return 0;
}
std::uintptr_t __fastcall fixtureGenerator(void* manager,const void* key,float parameter,void* output,std::uintptr_t optional,const void* names,bool reusable,bool quality){
  CHECK(reinterpret_cast<std::uintptr_t>(manager)==world->manager);std::int32_t pool=0;CHECK(readField(reinterpret_cast<std::uintptr_t>(key),0,pool)&&pool==1);CHECK(parameter==1.0f&&optional==0&&names==nullptr&&!reusable&&!quality);
  ++world->fixtureGenerators;world->sitem(reinterpret_cast<std::uintptr_t>(output),world->descriptors[0],world->bonusCount);return 0xfedcba9876543201ull;
}
void __fastcall fixtureConsumer(void* actor,void* target,const void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player&&reinterpret_cast<std::uintptr_t>(target)==world->target&&context==world->context.data());++world->fixtureConsumers;
  if(world->refuseAdd)return;
  std::int32_t key=1;auto output=reinterpret_cast<void*>(world->bonusPayload);
  const auto result=fixtureGenerator(reinterpret_cast<void*>(world->manager),&key,1.0f,output,0,nullptr,false,false);
  CHECK(result==0xfedcba9876543201ull);if(static_cast<std::uint8_t>(result))hookAddCore(actor,output,2,false,0,nullptr);
  if(world->disableDuring)setPickupHooksActive(false);
  if(!world->skipMain)hookAddCore(actor,reinterpret_cast<void*>(world->mainPayload),2,false,0,nullptr);
}
World::World(){
  std::fprintf(stderr,"WORLD_STAGE begin\n");std::fflush(stderr);world=this;clearRuntime();g_base.store(game.base);g_engine.store(engine.base);
  g_requestedActive.store(true);g_active.store(true);g_gameThread.store(GetCurrentThreadId());g_insideTick=true;
  for(const auto& spec:kDescriptors){
    const std::uintptr_t stackFn=spec.kind==DescriptorKind::Bullet?0x725ef0:spec.kind==DescriptorKind::SingleStack?0x84a10:0x70bf00;
    const std::uintptr_t protoFn=(spec.kind==DescriptorKind::Bullet||spec.kind==DescriptorKind::SingleStack)?0x84830:0x70bee0;
    const std::uintptr_t variantFn=spec.kind==DescriptorKind::Weapon?0x733610:0x84830;
    const std::uintptr_t challengeFn=spec.kind==DescriptorKind::Weapon?0x7335a0:0x84840;
    const std::uintptr_t slots[]={0x198,0x1b0,0x1b8,0x1c0,0x578,0x588,0xac8,0xc58};
    const std::uintptr_t functions[]={0xfa120,0x70c230,0x70c1f0,0x70c220,stackFn,protoFn,variantFn,challengeFn};
    for(unsigned i=0;i<8;++i)game.put(spec.table+slots[i],game.base+functions[i]);game.put(spec.table-8,game.base+spec.col);game.put(spec.col,std::uint32_t{1});game.put(spec.col+4,std::uint32_t{0});game.put(spec.col+0xc,static_cast<std::uint32_t>(spec.typeDescriptor));
  }
  game.put(0x1550c80+0x138,game.base+0x70c200);game.put(0x15538d0+0x138,game.base+0x70c200);game.put(0x154fe18+0x138,game.base+0x70c200);
  game.put(kControllerVptr+0x20,game.base+0x144470);
  std::size_t guardCount=0;const auto* guards=nativeInstructionGuards(guardCount);for(std::size_t i=0;i<guardCount;++i)if(guards[i].site==NativeGuardSite::LocalPlayerAnchor)game.copy(guards[i].rva,guards[i].bytes,guards[i].length);
  engine.jump(0x29a450,reinterpret_cast<std::uintptr_t>(&fixtureFindLocal));engine.jump(kGetLevelRva,reinterpret_cast<std::uintptr_t>(&fixtureLevel));engine.jump(0x2538c0,reinterpret_cast<std::uintptr_t>(&fixtureNetId));engine.jump(0x29d480,reinterpret_cast<std::uintptr_t>(&fixtureFind));engine.jump(0x13c920,reinterpret_cast<std::uintptr_t>(&fixturePosition));
  game.jump(GameLayout::skillReaderRva,reinterpret_cast<std::uintptr_t>(&fixtureSkill));game.jump(0x191c60,reinterpret_cast<std::uintptr_t>(&fixturePosition));
  game.copy(0x8e2d0,pickup_identity::kObserverBindBytes,sizeof(pickup_identity::kObserverBindBytes));
  {DWORD old=0;CHECK(VirtualProtect(game.bytes+0x8e000,4096,PAGE_EXECUTE_READWRITE,&old));}
  std::fprintf(stderr,"WORLD_STAGE thunks\n");std::fflush(stderr);player=allocate(0x2000);controller=allocate(0x100);level=allocate(0x1000);target=allocate(0x1800);aggregate=allocate(0xc0);money=allocate(0x80);repair=allocate(0x80);state=allocate(0x80);net=allocate(0x80);manager=allocate(0x200);
  auto root=allocate(0x600),ctx=allocate(0xc0),handle=allocate(0xc0),igsOwner=allocate(0x100),igsHandle=allocate(0x100),network=allocate(0x20),nativeLevel=allocate(0x900);
  game.put(GameLayout::localRootRva,root);field(root,0x540,ctx);field(ctx,0xb8,handle);field(handle,0x50,std::uintptr_t{1});field(handle,0x58,player);field(player,0,game.base+GameLayout::playerVtableRva);field(player,0x18,game.base+0x17029e0);field(player,0x28,game.base+0x1702250);field(player,0x48,igsOwner);field(igsOwner,0x48,igsHandle);field(igsHandle,0xa8,level);field(player,kControllerOffset,controller);field(controller,0,game.base+kControllerVptr);field(controller,8,player);field(player,0x125c,100.0f);field(player,0x50,std::uint8_t{0});
  const auto phaseObject = allocate(0x100);
  game.put(NightBinding{}.globalPointerRva, phaseObject);
  field(phaseObject, 0, game.base + NightBinding{}.expectedVtableRva);
  field(phaseObject, NightBinding{}.phaseOffset, std::uint32_t{1});
  field(igsOwner,0x20,target+0x28);field(igsOwner,0x50,std::int32_t{42});field(nativeLevel,0,engine.base+0x85f1c0);field(level,8,nativeLevel);field(igsOwner,0x48,nativeLevel);field(nativeLevel,0xa8,level);field(nativeLevel,0x7f8,std::uintptr_t{1});field(level,0xa48,manager);
  const auto& cls=kClasses[1];field(target,0,game.base+cls.primary);field(target,0x18,game.base+cls.control);field(target,0x28,game.base+cls.igs);for(const auto& c:kClasses){game.put(c.primary+0x598,game.base+c.query);game.put(c.primary+0x418,game.base+c.gate);game.put(c.primary+0x460,game.base+c.submit);}
  field(target,0x48,igsOwner);field(igsOwner,0x78,network);field(network,8,std::uint64_t{0x123456789ull});field(target,0x338,std::int32_t{1});game.put(0x1ba818c,std::uint32_t{0xffffffffu});field(target,0x4f0,std::uint32_t{0xffffffffu});field(target,0x20,igsOwner);field(igsOwner,0xe8,std::uintptr_t{1});field(target,0x58,game.base+cls.shared);
  auto skillsOwner=allocate(0x100),skillData=allocate(0x20),skillEntries=allocate(896*8),skillRow=allocate(0x20);field(player,0xe58,skillsOwner);field(skillsOwner,0xd0,skillData);field(skillData,0,skillEntries);field(skillEntries,0x32a*8,skillRow);field(skillRow,8,0.45f);
  field(player,0x930,game.base+0x1701b70);field(player,0x938,aggregate);field(aggregate,0,game.base+0x1728668);auto route=allocate(order.size()*4);game.copy(route-game.base,order.data(),order.size()*4);field(aggregate,0x90,route);field(aggregate,0x98,std::uint32_t{3});field(aggregate,0x40,money);field(aggregate,0x50,state);field(aggregate,0x58,net);field(aggregate,0x80,repair);field(money,0,game.base+0x1728d00);field(money,0x40,std::int32_t{500});field(repair,0,game.base+0x1728e68);field(repair,0x40,std::int32_t{200});field(repair,0x58,std::int32_t{11});field(state,0,game.base+0x1728500);field(state,8,std::uint32_t{2});field(net,0,game.base+0x1728dc0);field(net,0x58,std::int32_t{4});
  std::fprintf(stderr,"WORLD_STAGE identities\n");std::fflush(stderr);descriptor(0,0x154b570,1,1,1,"cash");descriptor(1,0x154b570,113,11,1,"parts");descriptor(2,0x1554f30,18,10,1,"pistol");descriptor(3,0x1550c80,50,6,1,"collect");descriptor(4,0x154eee8,6,17,10,"bundle");
  auto poolNode=allocate(0x40),poolData=allocate(8*8);game.put(0x1d0b2e8,std::int32_t{1});game.put(0x1927b24,-1.0f);game.put(0x1d0b2f0+0x68,poolNode+0x20);field(poolNode,0,std::int32_t{0});field(poolNode,8,poolData);field(poolNode,0x10,std::uint32_t{5});for(std::size_t i=0;i<5;++i)field(poolData,i*8,descriptors[i]);
  mainPayload=target+0x388;sitem(mainPayload,descriptors[0],100);bonusPayload=allocate(0xf0);sitem(bonusPayload,descriptors[0],150);
  lease.player=player;lease.controller=controller;lease.level=level;lease.thread=GetCurrentThreadId();lease.generation=41;g_budget.identity=lease;std::memcpy(context.data(),&player,8);
  lease.world = phaseObject;
  lease.phase = dying_light::policy::WorldPhase::Day;
  g_budget.identity = lease;
  g_consumerOverride.store(&fixtureConsumer);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&fixtureAdd));
}
void payloadAndReceipts(){
  World w;CHECK(validateLease(w.lease));TargetIdentity identity{w.target,&kClasses[1],42,0x20000u};
  run("payload policy filters quest algae, quest items, challenge, dockets, and non-recovery bullets",[&]{
    DescriptorInfo info;
    CHECK(descriptorInfo(w.descriptors[0],info) && payloadPolicy(info));
    CHECK(descriptorInfo(w.descriptors[3],info) && payloadPolicy(info));
    CHECK(descriptorInfo(w.descriptors[4],info) && payloadPolicy(info));
    info.id=276;CHECK(payloadPolicy(info));
    info.id=1529;CHECK(payloadPolicy(info));
    CHECK(descriptorInfo(w.descriptors[2],info));
    info.challenge=true;CHECK(!payloadPolicy(info));
    info.challenge=false;info.type=9;CHECK(!payloadPolicy(info));
    info.type=kBulletType;CHECK(!payloadPolicy(info,false));
  });
  run("submitTracked confirms native consumer money award once without replaying",[&]{
    resetTargetHistory();synchronizeHistory(w.lease);
    TargetPayload payload;CHECK(readTargetPayload(identity,payload) && sameTargetPayload(payload));
    const auto first=submitTracked(identity,w.context.data(),w.lease,payload);
    CHECK(first.status==ReceiptStatus::Confirmed && w.fixtureConsumers==1 && w.fixtureAdds==2);
    CHECK(w.field<std::int32_t>(w.money,0x40)==750 && g_transaction==nullptr);
    const auto second=submitTracked(identity,w.context.data(),w.lease,payload);
    CHECK(second.status==ReceiptStatus::NotSubmitted && w.fixtureConsumers==1);
  });
  run("native refusal enters blocked backoff with zero spam and resumes when inventory changes",[&]{
    resetTargetHistory();synchronizeHistory(w.lease);
    w.field(w.money,0x40,std::int32_t{500});w.fixtureConsumers=w.fixtureAdds=0;w.refuseAdd=true;
    TargetPayload payload;CHECK(readTargetPayload(identity,payload));
    const auto first=submitTracked(identity,w.context.data(),w.lease,payload);
    CHECK(first.status==ReceiptStatus::Blocked && w.fixtureConsumers==1);
    auto* entry=targetHistory(identity,w.lease,false);
    CHECK(entry && entry->blocked() && !entry->done() && !entry->quarantined());
    for(unsigned i=0;i<5;++i)CHECK(submitTracked(identity,w.context.data(),w.lease,payload).status==ReceiptStatus::NotSubmitted);
    CHECK(w.fixtureConsumers==1);
    w.refuseAdd=false;w.field(w.money,0x40,std::int32_t{499});
    const auto resumed=submitTracked(identity,w.context.data(),w.lease,payload);
    CHECK(resumed.status==ReceiptStatus::Confirmed && w.fixtureConsumers==2 && entry->done() && !entry->blocked());
    CHECK(w.field<std::int32_t>(w.money,0x40)==749);
  });
  run("switch off during consumer quarantines as SubmittedUnknown",[&]{
    resetTargetHistory();synchronizeHistory(w.lease);
    w.field(w.money,0x40,std::int32_t{500});w.fixtureConsumers=w.fixtureAdds=0;w.disableDuring=true;
    TargetPayload payload;CHECK(readTargetPayload(identity,payload));
    const auto res=submitTracked(identity,w.context.data(),w.lease,payload);
    CHECK(res.status==ReceiptStatus::SubmittedUnknown && g_transaction==nullptr);
    auto* entry=targetHistory(identity,w.lease,false);
    CHECK(entry && entry->quarantined() && !entry->done());
    w.disableDuring=false;setPickupHooksActive(true);CHECK(validateLease(w.lease));
    CHECK(submitTracked(identity,w.context.data(),w.lease,payload).status==ReceiptStatus::NotSubmitted && w.fixtureConsumers==1);
  });
  run("stale local actor fails before consumer",[&]{
    resetTargetHistory();synchronizeHistory(w.lease);
    TargetPayload payload;CHECK(readTargetPayload(identity,payload));
    const auto before=w.fixtureConsumers;
    w.field(w.player,0x125c,0.0f);
    CHECK(submitTracked(identity,w.context.data(),w.lease,payload).status==ReceiptStatus::NotSubmitted);
    CHECK(w.fixtureConsumers==before);
    w.field(w.player,0x125c,100.0f);CHECK(validateLease(w.lease));
  });
  run("observeNativeAdd outside transaction forwards all six arguments unchanged",[&]{
    seen=Seen{};
    const auto result=observeNativeAdd(recordingAdd,reinterpret_cast<void*>(0x11),reinterpret_cast<void*>(0x22),
                                       7u,true,3u,reinterpret_cast<void*>(0x44));
    CHECK(result==opaque && seen.add==1 && seen.actor==0x11 && seen.payload==0x22 &&
          seen.origin==7u && seen.inherited && seen.group==3u && seen.context==0x44);
  });
}
} // namespace fixture
int main(){SetUnhandledExceptionFilter(fixture::exceptionReport);CHECK(GetModuleHandleW(L"gamedll_x64_rwdi.dll")==nullptr);fixture::lifecycle();fixture::payloadAndReceipts();const auto realGameLoaded=GetModuleHandleW(L"gamedll_x64_rwdi.dll")!=nullptr;CHECK(!realGameLoaded);std::printf("RESULT cases_passed=%u assertions_passed=%u real_game_calls=%u fixture_only=1\n",fixture::cases,fixture::assertions.load(),realGameLoaded?1u:0u);return 0;}
