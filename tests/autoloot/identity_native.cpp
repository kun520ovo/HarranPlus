// Execute version-pinned native observer code only in self-owned allocations.
// No LoadLibrary, no object destructor entry, no game-process access.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "../../src/runtime/pickup_identity.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>
#ifdef NDEBUG
#error Native identity regressions require assertions
#endif
namespace pi=dying_light::runtime::pickup_identity;
namespace {
unsigned checks=0;
void check(bool ok,const char* name){if(!ok)std::fprintf(stderr,"identity-native check %u failed: %s\n",checks+1,name);assert(ok);++checks;}
std::string digest(const unsigned char* bytes,std::size_t size){
  BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
  DWORD objectSize=0,resultSize=0;std::array<unsigned char,32> result{};
  check(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0,"SHA256 provider");
  check(BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectSize),sizeof(objectSize),&resultSize,0)==0,"SHA256 object size");
  std::vector<unsigned char> object(objectSize);
  check(BCryptCreateHash(algorithm,&hash,object.data(),objectSize,nullptr,0,0)==0,"SHA256 init");
  check(size<=std::numeric_limits<ULONG>::max()&&BCryptHashData(hash,const_cast<PUCHAR>(bytes),static_cast<ULONG>(size),0)==0,"SHA256 bytes");
  check(BCryptFinishHash(hash,result.data(),static_cast<ULONG>(result.size()),0)==0,"SHA256 finish");
  BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);
  const char* hex="0123456789abcdef";std::string out;
  for(auto byte:result){out+=hex[byte>>4];out+=hex[byte&15];}return out;
}
struct Pe {
  std::vector<unsigned char> file;
  IMAGE_NT_HEADERS64 header{};
  std::vector<IMAGE_SECTION_HEADER> sections;
  Pe(const wchar_t* path,const char* expected){
    std::ifstream input(std::filesystem::path(path),std::ios::binary);
    check(static_cast<bool>(input),"read original DLL as data");
    file.assign(std::istreambuf_iterator<char>(input),{});
    check(digest(file.data(),file.size())==expected,"original DLL complete SHA256");
    IMAGE_DOS_HEADER dos{};check(file.size()>=sizeof(dos),"DOS bounds");std::memcpy(&dos,file.data(),sizeof(dos));
    check(dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>0&&static_cast<std::size_t>(dos.e_lfanew)+sizeof(header)<=file.size(),"PE offset bounds");
    std::memcpy(&header,file.data()+dos.e_lfanew,sizeof(header));
    check(header.Signature==IMAGE_NT_SIGNATURE&&header.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&header.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC,"Win64 PE");
    const auto start=static_cast<std::size_t>(dos.e_lfanew)+offsetof(IMAGE_NT_HEADERS64,OptionalHeader)+header.FileHeader.SizeOfOptionalHeader;
    check(start+header.FileHeader.NumberOfSections*sizeof(IMAGE_SECTION_HEADER)<=file.size(),"section bounds");
    sections.resize(header.FileHeader.NumberOfSections);std::memcpy(sections.data(),file.data()+start,sections.size()*sizeof(IMAGE_SECTION_HEADER));
  }
  std::vector<unsigned char> range(std::uint32_t rva,std::size_t size)const{
    for(const auto& s:sections){
      if(rva>=s.VirtualAddress&&rva-s.VirtualAddress<=s.SizeOfRawData&&size<=s.SizeOfRawData-(rva-s.VirtualAddress)){
        const auto off=static_cast<std::size_t>(s.PointerToRawData)+rva-s.VirtualAddress;
        check(off+size<=file.size(),"RVA raw-file bounds");return {file.begin()+off,file.begin()+off+size};
      }
    }
    check(false,"RVA has file backing");return {};
  }
};
struct Block {
  unsigned char* bytes;std::size_t size;
  explicit Block(std::size_t n):bytes(static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE))),size(n){assert(bytes);}
  ~Block(){VirtualFree(bytes,0,MEM_RELEASE);}
  std::uintptr_t at(std::size_t off=0)const{return reinterpret_cast<std::uintptr_t>(bytes)+off;}
  template<class T>void put(std::size_t off,T value){assert(off+sizeof(T)<=size);std::memcpy(bytes+off,&value,sizeof(value));}
  void copy(std::size_t off,const std::vector<unsigned char>& value){assert(off+value.size()<=size);std::memcpy(bytes+off,value.data(),value.size());}
  void code(std::size_t off,std::initializer_list<unsigned char> value){copy(off,std::vector<unsigned char>(value));}
};
struct GuardedNode {std::uint64_t before=0x13579bdf2468ace0ULL;pi::Observer node;std::uint64_t after=0xfedcba9876543210ULL;};
static_assert(std::is_trivially_destructible_v<pi::Observer>);
static_assert(std::is_trivially_destructible_v<GuardedNode>);
// Models the production storage property, not its history algorithm. Nodes never
// move, destruct, or get cleared while attached; native code owns their links.
std::array<GuardedNode,64> fixedNodes{};
std::uintptr_t address(const pi::Observer& n){return reinterpret_cast<std::uintptr_t>(&n);}
bool zero(const pi::Observer& n){return !n.shared&&!n.object&&!n.prev&&!n.next;}
std::uintptr_t head(const Block& root){std::uintptr_t p=0;std::memcpy(&p,root.bytes+0x60,8);return p;}
void guards(){for(const auto& n:fixedNodes)check(n.before==0x13579bdf2468ace0ULL&&n.after==0xfedcba9876543210ULL,"observer writes stay within four qwords");}
void chain(const Block& root,std::initializer_list<const pi::Observer*> expected){
  std::uintptr_t current=head(root),previous=0;
  for(const auto* node:expected){check(current==address(*node),"exact intrusive-list order");
    check(node->shared==root.at(0x58)&&node->object==root.at()&&node->prev==previous,"shared/object/previous links");
    previous=current;current=node->next;}
  check(current==0,"tail terminates");
}
struct Fixture {
  Block game{0x1200000},engine{0xb00000},root{0x100},secondRoot{0x100},owner{0x100},secondOwner{0x100};
  Block level{0x30},nativeLevel{0x100};
  std::vector<unsigned char> binder,invalidator;
  Fixture(const Pe& gameFile,const Pe& engineFile){
    binder=gameFile.range(0x8e2d0,120);
    check(sizeof(pi::kObserverBindBytes)==120&&std::memcmp(binder.data(),pi::kObserverBindBytes,120)==0,"production binder guard matches complete original 120 bytes");
    game.copy(0x8e2d0,binder);
    // Only the native head-test/unlink/zero loop [1103C9E,1103CF0).
    // Synthetic MOV R8,RCX restores its already-established input, and RET
    // replaces the external IGS destructor tail. No vtable writes or destructor
    // call/jump outside this bounded fragment can execute.
    invalidator=gameFile.range(0x1103c9e,0x52);game.copy(0x1103c9e,invalidator);
    game.code(0x1103c9b,{0x4c,0x8b,0xc1});game.code(0x1103cf0,{0xc3});
    engine.copy(0x252080,engineFile.range(0x252080,8));
    engine.copy(0x252280,engineFile.range(0x252280,16));
    nativeLevel.put(0,engine.at(0x85f1c0));nativeLevel.put(0xa8,level.at());level.put(8,nativeLevel.at());
    populate(root,owner,41);populate(secondRoot,secondOwner,42);
    check(pi::guards(game.at(),engine.at()),"complete production identity guards match original bytes");
    check(FlushInstructionCache(GetCurrentProcess(),game.bytes,game.size)!=0&&FlushInstructionCache(GetCurrentProcess(),engine.bytes,engine.size)!=0,"private native code flush");
    std::printf("native binder RVA=8e2d0 size=120 sha256=%s\n",digest(binder.data(),binder.size()).c_str());
    std::printf("native invalidation RVA=1103c9e size=82 sha256=%s; setup MOV R8,RCX, endpoint RET only\n",digest(invalidator.data(),invalidator.size()).c_str());
  }
  void populate(Block& r,Block& o,std::int32_t id){
    std::memset(r.bytes,0,r.size);std::memset(o.bytes,0,o.size);
    r.put(0,std::uintptr_t{0x1122334455667788ULL});r.put(0x20,o.at());r.put(0x48,o.at());
    r.put(0x58,std::uintptr_t{0x8877665544332211ULL});r.put(0x70,std::uint64_t{0xabcddcba});
    o.put(0x20,r.at(0x28));o.put(0x48,nativeLevel.at());o.put(0x50,id);
  }
  void invalidate(Block& r){
    std::array<unsigned char,0x100> before{};std::memcpy(before.data(),r.bytes,before.size());
    using Clear=void(__fastcall*)(void*);
    reinterpret_cast<Clear>(game.at(0x1103c9b))(reinterpret_cast<void*>(r.at(0x28)));
    std::memset(before.data()+0x60,0,8);
    check(std::memcmp(before.data(),r.bytes,before.size())==0,"bounded native invalidation only clears root head; object/vtables survive");
  }
};
void detachCases(Fixture& f){
  auto& a=fixedNodes[0].node;auto& b=fixedNodes[1].node;auto& c=fixedNodes[2].node;auto& d=fixedNodes[3].node;
  for(auto* node:{&a,&b,&c,&d})check(pi::attach(f.game.at(),*node,f.root.at()),"header attach executes original binder");
  chain(f.root,{&d,&c,&b,&a});
  const auto before=b;check(!pi::attach(f.game.at(),b,f.secondRoot.at())&&std::memcmp(&before,&b,sizeof(b))==0,"header refuses rebinding an already attached node");
  pi::detach(f.game.at(),d);check(zero(d),"head detach zeros all fields");chain(f.root,{&c,&b,&a});
  pi::detach(f.game.at(),b);check(zero(b),"middle detach zeros all fields");chain(f.root,{&c,&a});
  pi::detach(f.game.at(),a);check(zero(a),"tail detach zeros all fields");chain(f.root,{&c});
  pi::detach(f.game.at(),c);check(zero(c),"singleton detach zeros all fields");chain(f.root,{});
  pi::detach(f.game.at(),c);chain(f.root,{});check(zero(c),"detached node detach is inert");
  check(pi::attach(f.game.at(),a,f.root.at())&&pi::attach(f.game.at(),b,f.root.at()),"prepare direct native rebind");
  reinterpret_cast<pi::Bind>(f.game.at(0x8e2d0))(&b,reinterpret_cast<void*>(f.secondRoot.at(0x58)),f.secondRoot.bytes);
  chain(f.root,{&a});chain(f.secondRoot,{&b});
  pi::detach(f.game.at(),a);pi::detach(f.game.at(),b);guards();
}
void invalidationCases(Fixture& f){
  // A zero-node object is a valid early exit, without touching object fields.
  f.invalidate(f.root);chain(f.root,{});
  for(std::size_t count:{1u,3u,64u}){
    for(std::size_t i=0;i<count;++i)check(pi::attach(f.game.at(),fixedNodes[i].node,f.root.at()),"register stable observer for destruction");
    f.invalidate(f.root);check(head(f.root)==0,"native invalidation empties list");
    for(std::size_t i=0;i<count;++i){check(zero(fixedNodes[i].node),"original fragment clears shared/object/prev/next");pi::detach(f.game.at(),fixedNodes[i].node);}
    guards();
  }
  // Stop-equivalent retention: no observer callback, detach, or reset occurs.
  // A separate native owner can still add/remove its own node around our passive
  // fixed node. The original invalidator remains sufficient afterwards.
  auto& passive=fixedNodes[0].node;auto& native=fixedNodes[1].node;
  check(pi::attach(f.game.at(),passive,f.root.at()),"register node retained across passive stop");
  const auto saved=passive;check(pi::attached(passive,f.root.at()),"passive node stays attached with stable address");
  check(std::memcmp(&saved,&passive,sizeof(passive))==0,"stop-equivalent does not mutate linked storage");
  reinterpret_cast<pi::Bind>(f.game.at(0x8e2d0))(&native,reinterpret_cast<void*>(f.root.at(0x58)),f.root.bytes);
  chain(f.root,{&native,&passive});pi::detach(f.game.at(),native);chain(f.root,{&passive});
  f.invalidate(f.root);check(zero(passive)&&zero(native),"later original destruction clears retained passive node");guards();
}
void captureAndReuse(Fixture& f){
  pi::Snapshot before{},after{};
  check(pi::capture(f.engine.at(),f.root.at(),f.level.at(),before),"capture follows original local lookup and native fallback without network data");
  check(before.root==f.root.at()&&before.owner==f.owner.at()&&before.nativeLevel==f.nativeLevel.at()&&before.id==41,"captured exact closed identity");
  auto& oldWatch=fixedNodes[0].node;auto& newWatch=fixedNodes[1].node;
  check(pi::attach(f.game.at(),oldWatch,f.root.at()),"watch original entity");
  check(pi::capture(f.engine.at(),f.root.at(),f.level.at(),after)&&pi::same(before,after)&&pi::attached(oldWatch,f.root.at()),"live identity and observer agree");
  f.owner.put(0x40,std::uint64_t{1ULL<<33});check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"destroyed bit rejects while old object still allocated");
  f.invalidate(f.root);check(zero(oldWatch),"old watch receives native destruction invalidation");
  // Reuse every identity scalar, including root address, native-owner address,
  // native level, local ID, and type sentinels. No allocator assumption is used.
  f.populate(f.root,f.owner,41);
  check(pi::capture(f.engine.at(),f.root.at(),f.level.at(),after)&&pi::same(before,after),"same-address same-local-ID reuse deliberately defeats plain snapshot equality");
  check(!pi::attached(oldWatch,f.root.at())&&zero(oldWatch),"old watch does not revive on identical scalar identity");
  check(pi::attach(f.game.at(),newWatch,f.root.at()),"new entity requires explicit fresh watch registration");chain(f.root,{&newWatch});
  pi::detach(f.game.at(),oldWatch);chain(f.root,{&newWatch});check(zero(oldWatch),"detaching invalidated old watch cannot touch replacement object");
  pi::detach(f.game.at(),newWatch);
  // Header rejection controls exercise O(1) pointer, back-ref, level, and vtable validation.
  f.root.put(0x20,f.secondOwner.at());check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"control/IGS owner mismatch rejected");f.root.put(0x20,f.owner.at());
  f.owner.put(0x20,f.secondRoot.at(0x28));check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"native owner back-reference mismatch rejected");f.owner.put(0x20,f.root.at(0x28));
  f.nativeLevel.put(0xa8,std::uintptr_t{0});check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"native level ILevel mismatch rejected");f.nativeLevel.put(0xa8,f.level.at());
  f.level.put(8,std::uintptr_t{0});check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"ILevel native level mismatch rejected");f.level.put(8,f.nativeLevel.at());
  f.owner.put(0x48,std::uintptr_t{0});check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"missing native level on owner rejected");f.owner.put(0x48,f.nativeLevel.at());
  f.nativeLevel.put(0,std::uintptr_t{0});check(!pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"unknown native level vtable rejected");f.nativeLevel.put(0,f.engine.at(0x85f1c0));
  check(pi::capture(f.engine.at(),f.root.at(),f.level.at(),after),"valid capture restored after every rejection case");guards();
}
}
int wmain(int argc,wchar_t** argv){
  check(argc==3,"arguments: original gamedll and engine DLL data paths");
  check(GetModuleHandleW(L"gamedll_x64_rwdi.dll")==nullptr&&GetModuleHandleW(L"engine_x64_rwdi.dll")==nullptr,"game DLLs not loaded before fixture");
  const Pe game(argv[1],"59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa");
  const Pe engine(argv[2],"4e4fb486758ffeffa8970d8b1cce9216bcb9b0a7026f6ef844ebd4fa753c2633");
  {Fixture fixture(game,engine);detachCases(fixture);invalidationCases(fixture);captureAndReuse(fixture);}
  for(const auto& node:fixedNodes)check(zero(node.node),"all fixed observers invalidated or detached before fixture storage release");
  check(GetModuleHandleW(L"gamedll_x64_rwdi.dll")==nullptr&&GetModuleHandleW(L"engine_x64_rwdi.dll")==nullptr,"game DLLs never loaded");
  std::printf("PASS identity-native: %u assertions; original 120-byte binder, bounded 82-byte native invalidation loop, exact local lookup/resolver, stable-node detach/stop-retention/ABA controls; private memory only.\n",checks);
}
