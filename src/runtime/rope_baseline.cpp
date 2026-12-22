#include "rope_baseline.hpp"
#include "game_bindings.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
namespace dying_light::runtime {
namespace {
constexpr char kSkillName[] = "UltimateSurvivor";
constexpr std::uintptr_t kNameRootRva = addresses::game::player::kNameRootRva;
template<class T> bool get(BaselineRead read, void* context, std::uintptr_t address, T& value) noexcept {
  return address != 0 && read != nullptr && read(context,address,&value,sizeof(value));
}
bool visit(std::array<std::uintptr_t,256>& seen, std::size_t& count, std::uintptr_t node) noexcept {
  if (node < 24 || count >= seen.size()) return false;
  for (std::size_t i=0;i<count;++i) if (seen[i]==node) return false;
  seen[count++]=node; return true;
}
std::optional<std::int16_t> nameId(std::uintptr_t root, BaselineRead read, void* context) noexcept {
  if (!root) return std::nullopt; // 未加载名称库不是“未学技能”的证据。
  std::array<std::uintptr_t,256> seen{};std::size_t count=0;
  while(root) {
    if(!visit(seen,count,root)) return std::nullopt;
    std::uintptr_t text=0,next=0;std::int32_t length=0;
    if(!get(read,context,root-24,text)||!get(read,context,root-16,length)||length<0||length>127) return std::nullopt;
    std::array<char,128> name{};
    if(text) {
      if(!read(context,text,name.data(),static_cast<std::size_t>(length)+1)||name[length]!=0) return std::nullopt;
      for(std::int32_t i=0;i<length;++i) if(name[i]==0) return std::nullopt;
    } else if(length!=0) return std::nullopt;
    const auto comparison=std::strcmp(name.data(),kSkillName);
    if(comparison==0) {
      std::int16_t id=-1;
      return get(read,context,root-8,id)&&id>=0 ? std::optional<std::int16_t>{id}:std::nullopt;
    }
    if(!get(read,context,root+(comparison<0?16:0),next)) return std::nullopt;
    root=next;
  }
  return std::nullopt;
}
std::optional<std::int16_t> learnedLevel(std::uintptr_t root, std::int16_t id,
                                       BaselineRead read, void* context) noexcept {
  std::array<std::uintptr_t,256> seen{};std::size_t count=0;
  while(root) {
    if(!visit(seen,count,root))return std::nullopt;
    std::int16_t key=-1,level=-1;std::uintptr_t next=0;
    if(!get(read,context,root-16,key))return std::nullopt;
    if(key==id) {
      // 原XML max_level=1；异常值保持未知，不把损坏状态当倍率依据。
      if(!get(read,context,root-10,level)||level<0||level>1)return std::nullopt;
      return level;
    }
    if(!get(read,context,root+(key<id?16:0),next))return std::nullopt;
    root=next;
  }
  return std::int16_t{0};
}
}
std::optional<float> originalRopeMaximum(const SkillBaselineView& view,BaselineRead read,void* context) noexcept {
  if(!std::isfinite(view.currentRopeBase)||!std::isfinite(view.currentRopeAdd)||
     !std::isfinite(view.currentRopeMultiplier)||!std::isfinite(view.currentRopeEffective)||
     std::fabs(view.currentRopeBase-3.0f)>0.0001f)return std::nullopt;
  const auto expected=view.currentRopeBase*(1.0f+view.currentRopeMultiplier)+view.currentRopeAdd;
  if(!std::isfinite(expected)||std::fabs(expected-view.currentRopeEffective)>0.01f)return std::nullopt;
  const auto id=nameId(view.nameRoot,read,context);if(!id)return std::nullopt;
  const auto level=learnedLevel(view.learnedRoot,*id,read,context);if(!level)return std::nullopt;
  // 新资源仅移除了原UltimateSurvivor的Rope+1.5；保留其它add/mul。
  const auto maximum=1.0f*(1.0f+view.currentRopeMultiplier)+view.currentRopeAdd+1.5f*static_cast<float>(*level);
  return std::isfinite(maximum)&&maximum>0.0f ? std::optional<float>{maximum}:std::nullopt;
}
bool sameRopeBaseline(const RopeBaselineSnapshot& a,const RopeBaselineSnapshot& b) noexcept {
  return sameSelectedSkillSnapshot(a.selected,b.selected) &&
    a.state==b.state && a.table==b.table && a.entries==b.entries && a.entry==b.entry &&
    a.stateVptr==b.stateVptr && a.localStateVptr==b.localStateVptr &&
    a.globalStateVptr==b.globalStateVptr && a.nameRoot==b.nameRoot && a.learnedRoot==b.learnedRoot &&
    a.predicate==b.predicate && a.playerVptr==b.playerVptr && a.selectorFlag==b.selectorFlag &&
    a.localStateSelected==b.localStateSelected && a.originalMaximum==b.originalMaximum &&
    a.view.currentRopeBase==b.view.currentRopeBase && a.view.currentRopeAdd==b.view.currentRopeAdd &&
    a.view.currentRopeMultiplier==b.view.currentRopeMultiplier && a.view.currentRopeEffective==b.view.currentRopeEffective;
}
std::optional<RopeBaselineSnapshot> readRopeBaselineSnapshot(std::uintptr_t base,std::uintptr_t player,
    std::uintptr_t actualTable,BaselineRead reader,void* context) noexcept {
  if(!base || !player || !actualTable || !reader)return std::nullopt;
  auto capture=[&]() -> std::optional<RopeBaselineSnapshot> {
    RopeBaselineSnapshot out;
    const auto selected=readSelectedSkillSnapshot(base,player,reader,context);
    if(!selected||selected->table!=actualTable)return std::nullopt;
    out.selected=*selected;out.selectorFlag=selected->selectorFlag;
    out.playerVptr=selected->playerVptr;out.predicate=selected->predicate;
    out.localStateSelected=selected->localStateSelected;
    out.state=selected->state;out.stateVptr=selected->stateVptr;
    out.table=selected->table;out.entries=selected->entries;
    // The unselected state is irrelevant and may be absent in native gameplay.
    if(out.localStateSelected)out.localStateVptr=out.stateVptr;
    else out.globalStateVptr=out.stateVptr;
    if(
       !get(reader,context,out.state+0xd8,out.learnedRoot) ||
       !get(reader,context,base+kNameRootRva,out.nameRoot) || !out.nameRoot ||
       !get(reader,context,out.table,out.entries) || !out.entries ||
       !get(reader,context,out.entries+92*8,out.entry) || !out.entry ||
       !get(reader,context,out.entry+8,out.view.currentRopeEffective) ||
       !get(reader,context,out.entry+12,out.view.currentRopeBase) ||
       !get(reader,context,out.entry+16,out.view.currentRopeAdd) ||
       !get(reader,context,out.entry+20,out.view.currentRopeMultiplier))return std::nullopt;
    out.view.nameRoot=out.nameRoot;out.view.learnedRoot=out.learnedRoot;
    const auto maximum=originalRopeMaximum(out.view,reader,context);
    if(!maximum)return std::nullopt;
    out.originalMaximum=*maximum;
    return out;
  };
  const auto before=capture(),after=capture();
  return before && after && sameRopeBaseline(*before,*after)?after:std::nullopt;
}
std::optional<RopeBaselineSnapshot> freshRopeBaselineSnapshot(std::uintptr_t base,std::uintptr_t player,
    std::uintptr_t actualTable) noexcept {
  const auto current=freshLocalPlayer(base);
  if(!current || *current!=player)return std::nullopt;
  return readRopeBaselineSnapshot(base,player,actualTable,readSelfMemory,nullptr);
}
std::optional<float> freshOriginalRopeMaximum(std::uintptr_t base,std::uintptr_t player,
    std::uintptr_t actualTable) noexcept {
  const auto snapshot=freshRopeBaselineSnapshot(base,player,actualTable);
  return snapshot?std::optional<float>{snapshot->originalMaximum}:std::nullopt;
}
std::optional<float> calibratedRopeRecharge(float actualNewMaximum,float originalCost,float originalMaximum) noexcept {
  if(!std::isfinite(actualNewMaximum)||!std::isfinite(originalCost)||!std::isfinite(originalMaximum)||
     actualNewMaximum<=0.0f||originalCost<=0.0f||originalMaximum<=0.0f)return std::nullopt;
  const auto value=actualNewMaximum*originalCost*10.0f/(originalMaximum*3.0f);
  return std::isfinite(value)&&value>0.0f ? std::optional<float>{value}:std::nullopt;
}
}
