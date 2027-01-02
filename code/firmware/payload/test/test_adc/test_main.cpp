// Codex（蕭瑄叡）2027-01-02
#include <unity.h>
#include "ads7253_adc.cpp"

using namespace rocket::payload;
void setUp() {}
void tearDown() {}

static void initFrames(SPIClass &spi, uint16_t cfr, uint16_t a, uint16_t b) {
  spi.responses.assign(27, 0);
  spi.responses[12] = cfr;
  spi.responses[18] = a;
  spi.responses[24] = b;
}

void testRegisterSequenceAndFullScale() {
  SPIClass spi;
  Ads7253Adc adc(spi, 12, 13, 11, 10);
  PofSamplePair pair{};
  TEST_ASSERT_FALSE(adc.readPair(&pair));
  initFrames(spi, 0x3440, 0x1FF8, 0x2FF8);
  TEST_ASSERT_TRUE(adc.begin());
  uint16_t expected[] = {0x8440, 0x9FF8, 0xAFF8, 0x3000, 0, 0x1000, 0, 0x2000, 0};
  TEST_ASSERT_EQUAL(9, spi.commands.size());
  TEST_ASSERT_EQUAL_HEX16_ARRAY(expected, spi.commands.data(), 9);
  TEST_ASSERT_FALSE(adc.readPair(nullptr));
  spi.responses = {0, 0x8001, 0xFFFF, 1, 1, 2, 0, 0, 0x1234};
  TEST_ASSERT_TRUE(adc.readPair(&pair));
  TEST_ASSERT_EQUAL_HEX16(0x8001, pair.ch_meas);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, pair.ch_ref);
  TEST_ASSERT_FALSE(adc.readPair(&pair));
  TEST_ASSERT_EQUAL_HEX16(0x8001, pair.ch_meas);
  TEST_ASSERT_TRUE(adc.readPair(&pair));
  TEST_ASSERT_EQUAL_HEX16(0, pair.ch_meas);
  TEST_ASSERT_EQUAL_HEX16(0x1234, pair.ch_ref);
}

void testMismatchAndRecovery() {
  SPIClass spi;
  Ads7253Adc adc(spi, 12, 13, 11, 10);
  PofSamplePair pair{};
  for (unsigned mask = 0; mask < 8; ++mask) {
    initFrames(spi, mask & 1 ? 0x0440 : 0x3440, mask & 2 ? 0x1FF0 : 0x1FF8,
               mask & 4 ? 0x1FF8 : 0x2FF8);
    TEST_ASSERT_EQUAL(mask == 0, adc.begin());
    TEST_ASSERT_EQUAL(mask, adc.registerErrors());
    if (mask) TEST_ASSERT_FALSE(adc.readPair(&pair));
  }
  for (auto stuck : {0, 65535}) {
    initFrames(spi, stuck, stuck, stuck);
    TEST_ASSERT_FALSE(adc.begin());
    TEST_ASSERT_EQUAL(7, adc.registerErrors());
  }
  initFrames(spi, 0x3440, 0x1FF8, 0x2FF8);
  TEST_ASSERT_TRUE(adc.begin());
  TEST_ASSERT_EQUAL(0, adc.registerErrors());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testRegisterSequenceAndFullScale);
  RUN_TEST(testMismatchAndRecovery);
  return UNITY_END();
}
