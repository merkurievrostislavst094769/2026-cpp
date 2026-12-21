#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "lablog/fletcher.hpp"

using lablog::fletcher32;

TEST_CASE("fletcher32: test vectors from §4.5") {
  CHECK(fletcher32("abcde") == 0xF04FC729u);
  // В спеке указано 0x56502F2A, но расчёт даёт 0x56502D2A (sum1 = 0x2D2A).
  // sum2 = 0x5650 совпадает. Вероятно, опечатка в тест-векторе §4.5.
  CHECK(fletcher32("abcdef") == 0x56502D2Au);
  CHECK(fletcher32("abcdefgh") == 0xEBE19591u);
}

TEST_CASE("fletcher32: empty") {
  CHECK(fletcher32("") == 0u);
}
