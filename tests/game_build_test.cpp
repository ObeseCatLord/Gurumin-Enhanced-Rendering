// Checks the generated GOG address table (src/gog_addresses.hpp) and its
// lookups in both directions. Build from the repository folder:
//   i686-w64-mingw32-g++ -std=c++17 -O1 -static tests/game_build_test.cpp -o build/game_build_test.exe
#include "../src/game_build.hpp"
#include <cassert>
#include <cstdio>

int main() {
  using namespace game_build;
  constexpr size_t count = sizeof(GogAddresses) / sizeof(GogAddresses[0]);
  for (size_t i = 1; i < count; ++i)
    assert(GogAddresses[i - 1].steam < GogAddresses[i].steam);
  for (size_t i = 0; i < count; ++i) {
    assert(GogAddresses[i].gog != NoAddress);
    assert(gogRva(GogAddresses[i].steam) == GogAddresses[i].gog);
    assert(steamRvaForGog(GogAddresses[i].gog) == GogAddresses[i].steam);
  }
  assert(gogRva(0x17ed) == 0x17ed); // launcher dialog return address
  assert(gogRva(0x22e480) == 0x22d920); // Menu_Main
  assert(gogRva(0x246a90) == NoAddress); // Steam keyboard, not in GOG
  assert(steamRvaForGog(1) == NoAddress);
  assert(buildWithTimestamp(0x553e3cc7)->build == Build::Steam);
  assert(buildWithTimestamp(0x553e3b6f)->build == Build::Gog);
  assert(!buildWithTimestamp(0));
  std::printf("game_build_test: %u addresses ok\n", unsigned(count));
}
