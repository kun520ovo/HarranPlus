#include "../../src/runtime/rope_baseline.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include <string>
#include <cstdio>
#include <limits>
#ifdef NDEBUG
#error Assertions must remain enabled
#endif
using namespace dying_light::runtime;
struct Memory {
  std::map<std::uintptr_t,std::vector<unsigned char>> cells;
  template<class T> void put(std::uintptr_t address,T value){auto& out=cells[address];out.resize(sizeof(value));std::memcpy(out.data(),&value,sizeof(value));}
  void text(std::uintptr_t address,const std::string& value){auto& out=cells[address];out.assign(value.begin(),value.end());out.push_back(0);}
};
bool read(void* context,std::uintptr_t address,void* output,std::size_t size) noexcept {
  auto& m=*static_cast<Memory*>(context);auto item=m.cells.find(address);
  if(item==m.cells.end()||item->second.size()!=size)return false;
  std::memcpy(output,item->second.data(),size);return true;
}
struct Mutation {
  Memory* memory = nullptr;
  std::uintptr_t trigger = 0;
  std::uint32_t triggerAt = 0, reads = 0;
  std::uintptr_t writeAddress = 0;
  std::vector<unsigned char> replacement;
};
bool readMutating(void* context,std::uintptr_t address,void* output,std::size_t size) noexcept {
  auto& mutation=*static_cast<Mutation*>(context);
  if(address==mutation.trigger && ++mutation.reads==mutation.triggerAt)
    mutation.memory->cells[mutation.writeAddress]=mutation.replacement;
  return read(mutation.memory,address,output,size);
}
template<class T> std::vector<unsigned char> raw(T value) {
  std::vector<unsigned char> bytes(sizeof(value));std::memcpy(bytes.data(),&value,sizeof(value));return bytes;
}
int main(){
  Memory m;const std::uintptr_t names=0x1000,levels=0x2000,string=0x7000;
  m.put(names-24,string);m.put(names-16,std::int32_t{16});m.put(names-8,std::int16_t{78});m.put(names,std::uintptr_t{0});m.put(names+16,std::uintptr_t{0});m.text(string,"UltimateSurvivor");
  m.put(levels-16,std::int16_t{78});m.put(levels-10,std::int16_t{0});m.put(levels,std::uintptr_t{0});m.put(levels+16,std::uintptr_t{0});
  SkillBaselineView view;view.nameRoot=names;view.learnedRoot=levels;
  auto maximum=originalRopeMaximum(view,read,&m);assert(maximum&&*maximum==1);
  auto time=calibratedRopeRecharge(3,.8f,*maximum);assert(time&&std::fabs(*time-8)<.0001f);
  m.put(levels-10,std::int16_t{1});maximum=originalRopeMaximum(view,read,&m);assert(maximum&&*maximum==2.5f);
  time=calibratedRopeRecharge(3,.8f,*maximum);assert(time&&std::fabs(*time-3.2f)<.0001f);
  const float oldSeconds=.8f*10/2.5f,newSeconds=*time/3;assert(std::fabs(oldSeconds/newSeconds-3)<.0001f);
  view.currentRopeMultiplier=.5f;view.currentRopeAdd=.2f;view.currentRopeEffective=4.7f;
  maximum=originalRopeMaximum(view,read,&m);assert(maximum&&std::fabs(*maximum-3.2f)<.0001f);
  time=calibratedRopeRecharge(4.7f,.8f,*maximum);assert(time&&std::fabs((.8f*10/ *maximum)/(*time/4.7f)-3)<.0001f);
  view.currentRopeEffective=99;assert(!originalRopeMaximum(view,read,&m));view.currentRopeEffective=4.7f;
  m.put(levels-10,std::int16_t{2});assert(!originalRopeMaximum(view,read,&m));m.put(levels-10,std::int16_t{1});
  view.nameRoot=0;assert(!originalRopeMaximum(view,read,&m));view.nameRoot=names;
  view.learnedRoot=0;maximum=originalRopeMaximum(view,read,&m);assert(maximum&&std::fabs(*maximum-1.7f)<.0001f);view.learnedRoot=levels;
  m.text(string,"UltimateSurvivoQ");m.put(names,names);assert(!originalRopeMaximum(view,read,&m));m.put(names,std::uintptr_t{0});m.text(string,"UltimateSurvivor");
  m.put(levels-16,std::int16_t{77});m.put(levels+16,levels);assert(!originalRopeMaximum(view,read,&m));m.put(levels-16,std::int16_t{78});m.put(levels+16,std::uintptr_t{0});
  m.put(names-16,std::int32_t{1000});assert(!originalRopeMaximum(view,read,&m));
  for(float value:{0.f,-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
    assert(!calibratedRopeRecharge(value,.8f,1));assert(!calibratedRopeRecharge(3,value,1));assert(!calibratedRopeRecharge(3,.8f,value));
  }
  // 同类但不同值的local/global状态；原flag1+常量false必须使用global学习Tree。
  const std::uintptr_t base=0x180000000ULL,player=0x10000,vt=base+0x1702c80;
  const std::uintptr_t local=0x20000,global=0x30000,localTable=0x40000,globalTable=0x50000;
  const std::uintptr_t localEntries=0x60000,globalEntries=0x61000,localEntry=0x62000,globalEntry=0x63000;
  m.put(player,vt);m.put(player+0x50,std::uint8_t{0});m.put(player+0xe58,local);
  m.put(base+0x1c122c8,global);m.put(local,std::uintptr_t{0x88000});m.put(global,std::uintptr_t{0x88000});
  m.put(local+0xd0,localTable);m.put(global+0xd0,globalTable);m.put(local+0xd8,std::uintptr_t{0});m.put(global+0xd8,levels);
  m.put(base+0x1d01e68,names);m.put(names-16,std::int32_t{16});m.put(levels-10,std::int16_t{1});
  m.put(localTable,localEntries);m.put(globalTable,globalEntries);m.put(localEntries+92*8,localEntry);m.put(globalEntries+92*8,globalEntry);
  for(auto entry:{localEntry,globalEntry}){m.put(entry+8,3.f);m.put(entry+12,3.f);m.put(entry+16,0.f);m.put(entry+20,0.f);}
  m.put(vt+0x9c8,base+0x84840);m.cells[base+0x84840]={0x32,0xc0,0xc3};
  auto localSnap=readRopeBaselineSnapshot(base,player,localTable,read,&m);
  assert(localSnap && localSnap->state==local && localSnap->localStateSelected && localSnap->originalMaximum==1.f);
  assert(!readRopeBaselineSnapshot(base,player,globalTable,read,&m));
  m.put(player+0x50,std::uint8_t{1});
  auto globalSnap=readRopeBaselineSnapshot(base,player,globalTable,read,&m);
  assert(globalSnap && globalSnap->state==global && !globalSnap->localStateSelected && globalSnap->originalMaximum==2.5f);
  assert(!readRopeBaselineSnapshot(base,player,localTable,read,&m));
  auto globalSeconds=calibratedRopeRecharge(3.f,.8f,globalSnap->originalMaximum);
  assert(globalSeconds && std::fabs(*globalSeconds-3.2f)<.0001f);
  assert(std::fabs((.8f*10.f/2.5f)/(*globalSeconds/3.f)-3.f)<.0001f);
  m.cells[base+0x84840]={0xb0,0x01,0xc3};
  auto predicateLocal=readRopeBaselineSnapshot(base,player,localTable,read,&m);assert(predicateLocal && predicateLocal->localStateSelected);
  m.cells[base+0x84840]={0x90,0x90,0xc3};assert(!readRopeBaselineSnapshot(base,player,localTable,read,&m));
  m.cells[base+0x84840]={0x32,0xc0,0xc3};
  auto changed=*globalSnap;changed.state+=8;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.table+=8;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.entry+=8;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.learnedRoot=0;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.selectorFlag=0;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.view.currentRopeEffective=4;assert(!sameRopeBaseline(*globalSnap,changed));
  changed=*globalSnap;changed.localStateVptr+=8;assert(!sameRopeBaseline(*globalSnap,changed));
  Memory layoutMismatch=m;layoutMismatch.put(local,std::uintptr_t{0x88000});layoutMismatch.put(global,std::uintptr_t{0x99000});
  assert(readRopeBaselineSnapshot(base,player,globalTable,read,&layoutMismatch)); // Unselected local type is irrelevant.
  Memory absentLocal=m;absentLocal.put(player+0xe58,std::uintptr_t{0});absentLocal.cells.erase(local);
  auto noLocal=readRopeBaselineSnapshot(base,player,globalTable,read,&absentLocal);
  assert(noLocal&&noLocal->originalMaximum==2.5f&&!noLocal->localStateSelected);
  absentLocal.put(player+0x50,std::uint8_t{0});assert(!readRopeBaselineSnapshot(base,player,globalTable,read,&absentLocal));
  Memory absentGlobal=m;absentGlobal.put(player+0x50,std::uint8_t{0});absentGlobal.cells.erase(base+0x1c122c8);
  assert(readRopeBaselineSnapshot(base,player,localTable,read,&absentGlobal));
  const std::uintptr_t otherTree=0x7100,otherEntries=0x7200,otherEntry=0x7300;
  m.put(otherTree-16,std::int16_t{78});m.put(otherTree-10,std::int16_t{0});
  m.put(otherTree,std::uintptr_t{0});m.put(otherTree+16,std::uintptr_t{0});
  m.put(otherEntries+92*8,otherEntry);m.put(otherEntry+8,3.f);m.put(otherEntry+12,3.f);
  m.put(otherEntry+16,0.f);m.put(otherEntry+20,0.f);
  const Memory stable=m;
  // 替代对象先完整映射，正例证明切换对象本身合法可读；负例只针对采样中途变化。
  Memory alternateTree=stable;alternateTree.put(global+0xd8,otherTree);
  auto alternateTreeSnapshot=readRopeBaselineSnapshot(base,player,globalTable,read,&alternateTree);
  assert(alternateTreeSnapshot && alternateTreeSnapshot->learnedRoot==otherTree && alternateTreeSnapshot->originalMaximum==1.f);
  Memory alternateEntries=stable;alternateEntries.put(globalTable,otherEntries);
  auto alternateEntrySnapshot=readRopeBaselineSnapshot(base,player,globalTable,read,&alternateEntries);
  assert(alternateEntrySnapshot && alternateEntrySnapshot->entries==otherEntries && alternateEntrySnapshot->entry==otherEntry);
  auto mutationFails=[&](std::uintptr_t writeAddress,std::vector<unsigned char> bytes) {
    Memory copy=stable;Mutation mutation{&copy,player+0x50,3,0,writeAddress,std::move(bytes)};
    return !readRopeBaselineSnapshot(base,player,globalTable,readMutating,&mutation).has_value();
  };
  assert(mutationFails(player+0x50,raw(std::uint8_t{0})));
  assert(mutationFails(global+0xd0,raw(localTable)));
  assert(mutationFails(global+0xd8,raw(otherTree)));
  assert(mutationFails(globalTable,raw(otherEntries)));
  assert(mutationFails(globalEntry+12,raw(4.f)));
  assert(mutationFails(globalEntry+20,raw(.5f)));
  auto beforeOriginalMax=readRopeBaselineSnapshot(base,player,globalTable,read,&m);assert(beforeOriginalMax);
  m.put(global+0xd8,otherTree);
  auto afterOriginalMax=readRopeBaselineSnapshot(base,player,globalTable,read,&m);assert(afterOriginalMax);
  assert(!sameRopeBaseline(*beforeOriginalMax,*afterOriginalMax));
  std::puts("Rope local/global selectors, actual mutating-reader snapshots, layout and exact 3x assertions passed; synthetic inputs only.");
}
