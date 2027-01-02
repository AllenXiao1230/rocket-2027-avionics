// Codex（蕭瑄叡）2027-01-02
#pragma once
#include <stdint.h>
#include <cassert>
#include <vector>

constexpr int MSBFIRST = 1, SPI_MODE1 = 1;
struct SPISettings {
  SPISettings(int hz, int order, int mode) {
    assert(hz == 4000000 && order == MSBFIRST && mode == SPI_MODE1);
  }
};
struct SPIClass {
  std::vector<uint16_t> commands, responses;
  unsigned index = 0;
  void begin(int, int, int, int) {}
  void beginTransaction(SPISettings) { index = 0; }
  uint16_t transfer16(uint16_t word) {
    assert(index < 3 && !responses.empty());
    if (index++ == 0) commands.push_back(word);
    else assert(word == 0);
    auto value = responses.front();
    responses.erase(responses.begin());
    return value;
  }
  void endTransaction() { assert(index == 3); }
};
