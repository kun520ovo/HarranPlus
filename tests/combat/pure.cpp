#include "../../src/runtime/combat_hooks.hpp"
#include <cassert>
#include <cmath>
#include <limits>
#include <cstdio>
#ifdef NDEBUG
#error Combat verification requires active assertions
#endif
using namespace dying_light::runtime;
int main() {
  unsigned checks=0;auto check=[&](bool value){assert(value);++checks;};
  check(combat::nightKickKnockbackCancelled);
  const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity(),huge=std::numeric_limits<float>::max();
  check(combat::uvExpiry(false,0.6f,0.0f,true,true,true));
  check(!combat::uvExpiry(false,0.625f,0.0f,true,true,true));
  check(combat::uvExpiry(false,3.05f,2.0f,true,true,true));
  check(!combat::uvExpiry(false,3.125f,2.0f,true,true,true));
  check(!combat::uvExpiry(false,0.6f,0.0f,false,true,true));
  check(!combat::uvExpiry(false,0.6f,0.0f,true,false,true));
  check(!combat::uvExpiry(false,0.6f,0.0f,true,true,false));
  check(!combat::uvExpiry(false,-1.0f,0.0f,true,true,true));
  check(!combat::uvExpiry(false,0.4f,0.0f,true,true,true));
  check(!combat::uvExpiry(false,nan,0.0f,true,true,true));
  check(!combat::uvExpiry(false,inf,0.0f,true,true,true));
  check(!combat::uvExpiry(false,0.6f,nan,true,true,true));
  check(!combat::uvExpiry(false,0.6f,inf,true,true,true));
  check(!combat::uvExpiry(false,0.6f,huge,true,true,true));
  check(!combat::uvExpiry(false,0.6f,-0.5f,true,true,true));
  check(combat::uvExpiry(false,0.3f,-0.25f,true,true,true));
  check(combat::uvExpiry(true,nan,nan,false,false,false));
  check(combat::uvExpiry(true,5.0f,0.0f,false,false,false));
  check(combat::uvExpiry(false,0.6f,0.0f,true,true,true));
  std::printf("combat UV fixed-window/deferral assertions: %u passed\n",checks);
}
