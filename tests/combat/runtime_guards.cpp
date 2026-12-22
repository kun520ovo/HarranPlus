// 自有VirtualAlloc和mock原函数；执行实际生产TLS/受理marker/窗口代码，不执行游戏。
#include "../../src/runtime/combat_hooks.cpp"
#include <cassert>
#include <cstdio>
#ifdef NDEBUG
#error Runtime guards require active assertions
#endif
using namespace dying_light::runtime;
static std::uintptr_t mockPlayer=0,mockItem=0,mockDesc=0,mockModule=0,mockPacket=0;
static bool mockType114=true,mockSkipHit=false,mockSkipMarker=false,mockReject=false;
static int mockFault=0;
static unsigned producerCalls=0,hitCalls=0;
static void put64(std::uintptr_t p,std::uintptr_t off,std::uintptr_t v){std::memcpy(reinterpret_cast<void*>(p+off),&v,8);}
static void put32(std::uintptr_t p,std::uintptr_t off,std::uint32_t v){std::memcpy(reinterpret_cast<void*>(p+off),&v,4);}
static void putFloat(std::uintptr_t p,std::uintptr_t off,float v){std::memcpy(reinterpret_cast<void*>(p+off),&v,4);}
static float getFloat(std::uintptr_t p,std::uintptr_t off){float v;std::memcpy(&v,reinterpret_cast<void*>(p+off),4);return v;}
static void* __fastcall currentItem(void* p){return mockType114&&reinterpret_cast<std::uintptr_t>(p)==mockPlayer?reinterpret_cast<void*>(mockItem):nullptr;}
static void* __fastcall packedDesc(const std::uint32_t*){return reinterpret_cast<void*>(mockDesc);}
static void __fastcall originalHit(void* m,void* packet){
  ++hitCalls;if(mockReject)return;
  const auto module=reinterpret_cast<std::uintptr_t>(m),p=reinterpret_cast<std::uintptr_t>(packet);
  std::uint32_t type=0;std::memcpy(&type,reinterpret_cast<void*>(p+0x3c),4);if(type!=0x26)return;
  float scalar=0;std::uint32_t flags=0;std::memcpy(&scalar,reinterpret_cast<void*>(p+0x5c),4);std::memcpy(&flags,reinterpret_cast<void*>(p+0x54),4);
  // mock原受理执行相同两个STORE；marker是实际生产回调，不能由字段增长替代。
  putFloat(module,0x4c0,scalar);putFloat(module,0x4bc,0.0f);
  if(!mockSkipMarker)DyingLightObserveUvAccepted(reinterpret_cast<void*>(module+(mockFault==1?8:0)),reinterpret_cast<void*>(p+(mockFault==2?8:0)),scalar+(mockFault==3?1.0f:0.0f),flags+(mockFault==4?1:0));
  const std::uint8_t bit=(flags>>22)&1u;std::memcpy(reinterpret_cast<void*>(module+0x4c4),&bit,1);
  if(mockFault==5)putFloat(module,0x4bc,0.1f);
  if(mockFault==6)put32(p,0x54,flags^2u);
  if(mockFault==7)g_receiptEpoch.fetch_add(1);
}
static void __fastcall originalProducer(void*,void*,float){++producerCalls;if(!mockSkipHit)volatileHitDetour(reinterpret_cast<void*>(mockModule),reinterpret_cast<void*>(mockPacket));}
static void seedJump(std::uintptr_t p,void* f){unsigned char bytes[12]={0x48,0xb8};const auto fn=reinterpret_cast<std::uintptr_t>(f);std::memcpy(bytes+2,&fn,8);bytes[10]=0xff;bytes[11]=0xe0;std::memcpy(reinterpret_cast<void*>(p),bytes,12);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(p),12);}
int main(){
  unsigned passed=0;auto check=[&](bool v){if(!v)std::fprintf(stderr,"actual UV guard check %u failed\n",passed+1);assert(v);++passed;};
  auto* image=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x1c20000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
  auto* arena=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x40000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));check(image&&arena);
  const auto base=reinterpret_cast<std::uintptr_t>(image),a=reinterpret_cast<std::uintptr_t>(arena);
  const auto root=a,context=a+0x1000,handle=a+0x2000,world=a+0x3000,otherWorld=a+0x4000;
  const auto player=a+0x5000,victim=a+0x9000,uv=a+0xe000,desc=a+0x12000,item=a+0x13000,damager=a+0x14000,module=a+0x16000,packet=a+0x1d000,receiver=a+0x1e000;
  put64(base,GameLayout::localRootRva,root);put64(root,0x540,context);put64(context,0xb8,handle);put64(handle,0x50,1);put64(handle,0x58,player);put64(player,0,base+GameLayout::playerVtableRva);
  put64(base,0x1c11bd0,world);put64(world,0,base+0x149f0a0);put32(world,0x90,6);put64(otherWorld,0,base+0x149f0a0);put32(otherWorld,0x90,6);
  std::size_t count=0;const auto* guards=nativeInstructionGuards(count);for(std::size_t i=0;i<count;++i)if(guards[i].site==NativeGuardSite::LocalPlayerAnchor||guards[i].site==NativeGuardSite::RopeOwnerGetter)std::memcpy(reinterpret_cast<void*>(base+guards[i].rva),guards[i].bytes,guards[i].length);
  put64(player,0xc50,uv);put64(uv,0,base+0x172ce30);put64(uv,8,player);put64(uv,0x18,base+0x172ce00);put32(uv,0x144,0x1234);putFloat(uv,0xc0,1.0f);putFloat(uv,0x50,1.0f);
  put64(item,0x58,base+0x1563750);put64(item,0x60,desc);put64(desc,0,base+0x1555fe0);put64(damager,0,base+kDamagerVptr);put64(damager,0x20,1);put64(damager,0x28,player+0x28);put64(damager,0x40,uv+0x18);
  put64(victim,0,base+0x1400000);put64(victim,0xd80,module);put64(victim,0x338,receiver);put64(victim,0xc90,0); // 原Volatile preset1的空LightReaction，不人工种旧模块。
  put64(module,0,base+kVolatileVptr);put64(module,0x40,victim);putFloat(module,0x4c,0.0f);
  put64(packet,0,base+kUvPacketVptr);put64(packet,8,player+0x28);put64(packet,0x10,victim+0x18);put32(packet,0x3c,0x26);arena[0x1d040]=1;put32(packet,0x54,0);putFloat(packet,0x5c,0.0f);
  mockPlayer=player;mockItem=item;mockDesc=desc;mockModule=module;mockPacket=packet;
  seedJump(base+0xbdd950,reinterpret_cast<void*>(&currentItem));seedJump(base+0x6f9e40,reinterpret_cast<void*>(&packedDesc));
  g_base.store(base);g_generation.store(8);g_state.store(CombatHookState::Running);g_active.store(true);g_requested.store(true);g_stopping.store(false);
  g_original[kUvIngressIndex].store(reinterpret_cast<void*>(&originalProducer));g_original[kVolatileHitIndex].store(reinterpret_cast<void*>(&originalHit));
  auto reset=[&]{eraseUvReceipt(victim);putFloat(module,0x4bc,-1.0f);putFloat(module,0x4c0,0.0f);put32(packet,0x54,0);putFloat(packet,0x5c,0.0f);mockFault=0;mockSkipHit=false;mockSkipMarker=false;mockReject=false;};
  auto receive=[&]{observeUvIngress(base+kUvIngressReturn,reinterpret_cast<void*>(damager),reinterpret_cast<void*>(victim),0.016f);};
  auto has=[&]{UvReceipt r;return findUvReceipt(module,r);};
  reset();receive();check(has());check(getFloat(module,0x4bc)==0.0f);check(getFloat(module,0x4c0)==0.0f);check(g_uvNativeWrites.load()==1);
  const auto receipts=g_uvReceipts.load();receive();receive();check(has());check(g_uvReceipts.load()==receipts+2);check(getFloat(module,0x4bc)==0.0f);check(getFloat(packet,0x5c)==0.0f); // 连续0重置不能以无增量误判。
  putFloat(module,0x4bc,0.5f);check(uvPredicate(module,false));putFloat(module,0x4bc,0.624f);check(uvPredicate(module,false));putFloat(module,0x4bc,0.625f);check(!uvPredicate(module,false));check(!has());
  reset();putFloat(packet,0x5c,2.0f);receive();check(has());putFloat(module,0x4bc,2.8f);check(uvPredicate(module,false));putFloat(module,0x4bc,3.125f);check(!uvPredicate(module,false));check(getFloat(module,0x4c0)==2.0f);
  reset();mockSkipHit=true;receive();check(!has());check(getFloat(module,0x4bc)==-1.0f);
  reset();mockReject=true;receive();check(!has());check(getFloat(module,0x4bc)==-1.0f);
  reset();mockSkipMarker=true;receive();check(!has());check(getFloat(module,0x4bc)==0.0f);check(!uvPredicate(module,false)); // mock写了原字段也不等于accepted。
  for(int fault=1;fault<=7;++fault){reset();mockFault=fault;receive();check(!has());}
  reset();volatileHitDetour(reinterpret_cast<void*>(module),reinterpret_cast<void*>(packet));check(!has()); // 当前UV激活而无producer TLS不能归因。
  reset();put64(packet,8,player+0x30);receive();check(!has());put64(packet,8,player+0x28);
  reset();put64(packet,0x10,victim+0x20);receive();check(!has());put64(packet,0x10,victim+0x18);
  reset();put32(packet,0x3c,0x25);receive();check(!has());put32(packet,0x3c,0x26);
  reset();arena[0x1d040]=0;receive();check(!has());arena[0x1d040]=1;
  reset();put64(packet,0,base+kUvPacketVptr+8);receive();check(!has());put64(packet,0,base+kUvPacketVptr);
  reset();putFloat(uv,0xc0,0.0f);receive();check(!has());putFloat(uv,0xc0,1.0f);
  reset();mockType114=false;receive();check(!has());mockType114=true;
  reset();arena[0x140df]=1;receive();check(!has());arena[0x140df]=0;
  reset();put64(damager,0x28,victim+0x28);receive();check(!has());put64(damager,0x28,player+0x28);
  reset();put64(module,0,base+0x145feb0);mockReject=true;receive();check(!has());check(getFloat(module,0x4bc)==-1.0f);put64(module,0,base+kVolatileVptr);
  reset();put64(module,0,base+0x1459878);receive();check(!has());put64(module,0,base+kVolatileVptr); // 非夜魔。
  reset();put64(module,0x40,player);receive();check(!has());put64(module,0x40,victim);
  reset();putFloat(module,0x4c,1.0f);receive();check(!has());putFloat(module,0x4c,0.0f);
  reset();put32(world,0x90,1);receive();check(!has());put32(world,0x90,6);
  reset();put32(world,0x90,8);receive();check(!has());put32(world,0x90,6);
  reset();observeUvIngress(base+0xac5a1a,reinterpret_cast<void*>(damager),reinterpret_cast<void*>(victim),0.016f);check(!has());
  reset();receive();putFloat(module,0x4bc,0.55f);check(uvPredicate(module,false));put64(packet,8,victim+0x28);volatileHitDetour(reinterpret_cast<void*>(module),reinterpret_cast<void*>(packet));check(!has());put64(packet,8,player+0x28);
  reset();receive();putFloat(module,0x4bc,0.55f);put64(base,0x1c11bd0,otherWorld);check(!uvPredicate(module,false));put64(base,0x1c11bd0,world);
  reset();receive();putFloat(module,0x4bc,0.55f);g_receiptEpoch.fetch_add(1);check(!uvPredicate(module,false));
  reset();receive();putFloat(module,0x4bc,0.55f);g_requested.store(false);check(!uvPredicate(module,false));check(uvPredicate(module,true));g_requested.store(true);
  reset();receive();putFloat(module,0x4bc,0.55f);check(uvPredicate(module,false));putFloat(module,0x4bc,0.0f);check(!uvPredicate(module,false)); // 未捕获重置撤销旧归因。
  reset();receive();putFloat(module,0x4bc,0.55f);putFloat(module,0x4c0,1.0f);check(!uvPredicate(module,false));
  reset();receive();putFloat(module,0x4bc,0.55f);put64(victim,0x338,receiver+8);check(!uvPredicate(module,false));put64(victim,0x338,receiver);
  reset();receive();putFloat(module,0x4bc,0.55f);put32(uv,0x144,0x5678);check(!uvPredicate(module,false));put32(uv,0x144,0x1234);
  reset();receive();putFloat(module,0x4bc,0.55f);putFloat(uv,0xc0,0.0f);putFloat(uv,0x50,0.0f);check(uvPredicate(module,false));putFloat(uv,0xc0,1.0f);putFloat(uv,0x50,1.0f); // 原已受理的末次beam保留有限窗口。
  reset();put32(packet,0x54,1u<<22);receive();check(has());check(arena[0x164c4]==1); // 原flag22匹配，但不赋UV语义。
  // 未受理/非UV不触原timer：已有本地receipt保留同version，而非重新归因。
  reset();putFloat(packet,0x5c,1.0f);receive();UvReceipt prior,after;
  check(findUvReceipt(module,prior));put32(packet,0x3c,0x25);putFloat(packet,0x5c,9.0f);
  volatileHitDetour(reinterpret_cast<void*>(module),reinterpret_cast<void*>(packet));
  check(findUvReceipt(module,after));check(after.version==prior.version&&after.producerSerial==prior.producerSerial);
  check(getFloat(module,0x4bc)==0.0f&&getFloat(module,0x4c0)==1.0f);
  put32(packet,0x3c,0x26);putFloat(packet,0x5c,1.0f);putFloat(module,0x4bc,1.6f);check(uvPredicate(module,false));
  reset();putFloat(packet,0x5c,1.0f);receive();check(findUvReceipt(module,prior));
  mockReject=true;putFloat(packet,0x5c,3.0f);receive();mockReject=false;
  check(findUvReceipt(module,after));check(after.version==prior.version&&after.producerSerial==prior.producerSerial);
  check(getFloat(module,0x4bc)==0.0f&&getFloat(module,0x4c0)==1.0f);
  putFloat(packet,0x5c,1.0f);putFloat(module,0x4bc,1.6f);check(uvPredicate(module,false));
  // 原accepted非本地刺激：即使0->0、duration相同，也作废旧本地归因。
  reset();putFloat(packet,0x5c,1.0f);receive();check(has());const auto foreignWrites=g_uvNativeWrites.load();
  put64(packet,8,victim+0x28);volatileHitDetour(reinterpret_cast<void*>(module),reinterpret_cast<void*>(packet));
  put64(packet,8,player+0x28);check(!has());check(g_uvNativeWrites.load()==foreignWrites+1);
  check(getFloat(module,0x4bc)==0.0f&&getFloat(module,0x4c0)==1.0f);putFloat(module,0x4bc,1.6f);check(!uvPredicate(module,false));
  reset();putFloat(packet,0x5c,1.0f);receive();check(has());arena[0x140df]=1;receive();arena[0x140df]=0;
  check(!has());putFloat(module,0x4bc,1.6f);check(!uvPredicate(module,false));
  // 新本地accepted刺激换version/serial并绑定原新duration；不叠乘旧窗口。
  reset();putFloat(packet,0x5c,1.0f);receive();check(findUvReceipt(module,prior));
  putFloat(packet,0x5c,2.0f);put32(packet,0x54,1u<<22);receive();check(findUvReceipt(module,after));
  check(after.version!=prior.version&&after.producerSerial!=prior.producerSerial);
  check(after.origin.player==player&&after.target.victim==victim&&after.target.module==module);
  check(after.target.elapsed==0.0f&&after.target.duration==2.0f&&after.target.rawFlag==1);
  check(getFloat(module,0x4bc)==0.0f&&getFloat(module,0x4c0)==2.0f);
  putFloat(module,0x4bc,2.8f);check(uvPredicate(module,false));putFloat(module,0x4bc,3.125f);check(!uvPredicate(module,false));check(!has());
  check(producerCalls>0&&hitCalls>0);check(g_uvProducer.verified==false&&g_uvHit.verified==false);check(g_inFlight.load()==0);check(g_depth==0);
  VirtualFree(arena,0,MEM_RELEASE);VirtualFree(image,0,MEM_RELEASE);
  std::printf("actual producer/Volatile/native-write/window synthetic assertions: %u passed; game_calls0\n",passed);
}
