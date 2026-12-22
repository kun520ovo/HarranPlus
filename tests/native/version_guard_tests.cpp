#include "../../src/runtime/version_guard.hpp"
#include <cassert>
#include <cstdio>
#include <windows.h>
int main() {
  using namespace dying_light::runtime;
  std::string digest;
  assert(!hashLoadedModuleFile(nullptr, digest));
  assert(digest.empty());
  HMODULE self = GetModuleHandleW(nullptr);
  assert(self);
  assert(hashLoadedModuleFile(self, digest));
  assert(digest.size() == 64);
  assert(!validateGameIdentity(self));
  assert(!validateOriginalInstructions(nullptr));
  std::puts("Module SHA-256 and mismatched-game guard checks passed.");
}
