// Execute ONLY a self-owned relocation fixture of CF0070's 49-byte early
// guard and 28-byte zero-return epilogue. The positive branch is an explicit
// synthetic sentinel store, not the rest of Game and not a gameplay proof.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#ifdef NDEBUG
#error Zero-debit tests require active assertions
#endif
int main(){
  const std::uint8_t prefix[]={0x48,0x8b,0xc4,0x48,0x89,0x68,0x20,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x44,0x0f,0x29,0x40,0xc8,0x41,0x8b,0xe8,0x44,0x0f,0x29,0x48,0xb8,0x44,0x0f,0x28,0xc1,0x45,0x0f,0x57,0xc9,0x48,0x8b,0xf1,0x45,0x0f,0x2f,0xc1,0x0f,0x86,0x99,0x02,0x00,0x00};
  const std::uint8_t epilogue[]={0x48,0x8b,0xac,0x24,0xa8,0x00,0x00,0x00,0x44,0x0f,0x28,0x44,0x24,0x50,0x44,0x0f,0x28,0x4c,0x24,0x40,0x48,0x81,0xc4,0x80,0x00,0x00,0x00,0x5e,0xc3};
  // R5 retains the complete original 29-byte zero-return epilogue, including RET.
  static_assert(sizeof(prefix)==49&&sizeof(epilogue)==29);
  auto* code=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));assert(code);
  std::memcpy(code,prefix,sizeof(prefix));
  const std::int32_t relative=3;std::memcpy(code+45,&relative,4);
  const std::uint8_t sentinel[]={0xc6,0x06,0x01};std::memcpy(code+49,sentinel,3);std::memcpy(code+52,epilogue,sizeof(epilogue));
  FlushInstructionCache(GetCurrentProcess(),code,81);
  using Debit=void(__fastcall*)(void*,float,std::int32_t);const auto function=reinterpret_cast<Debit>(code);
  unsigned checks=0;std::array<std::uint8_t,128> object{};
  for(const float amount:{0.0f,-0.0f,-1.0f,std::numeric_limits<float>::quiet_NaN()})for(const std::int32_t reason:{-17,0,1,2,3,4,5,6,7}){
    object.fill(0x5a);const auto before=object;function(object.data(),amount,reason);assert(object==before);++checks;
  }
  object.fill(0x5a);function(object.data(),0.125f,0);assert(object[0]==1);++checks;
  for(std::size_t i=1;i<object.size();++i){assert(object[i]==0x5a);++checks;}
  VirtualFree(code,0,MEM_RELEASE);
  std::printf("original CF0070 early guard/zero epilogue relocation fixture: %u assertions passed; positive branch is a synthetic sentinel; game_calls=0\n",checks);
}
