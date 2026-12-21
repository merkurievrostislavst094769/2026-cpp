#include "lablog/fletcher.hpp"

namespace lablog {

std::uint32_t fletcher32(std::string_view data) {
  std::uint32_t sum1 = 0;
  std::uint32_t sum2 = 0;
  std::size_t n = data.size();
  std::size_t i = 0;

  // Пары байтов как 16-битные слова little-endian (первый байт — младший).
  while (i + 1 < n) {
    std::uint16_t word = static_cast<std::uint16_t>(static_cast<unsigned char>(data[i]) |
                                                    (static_cast<unsigned char>(data[i + 1]) << 8));
    sum1 += word;
    sum2 += sum1;
    i += 2;
  }
  // Нечётный последний байт дополняется 0x00 (старший байт слова).
  if (i < n) {
    std::uint16_t word = static_cast<std::uint16_t>(static_cast<unsigned char>(data[i]));
    sum1 += word;
    sum2 += sum1;
  }

  sum1 %= 65535;
  sum2 %= 65535;
  return (sum2 << 16) | sum1;
}

}  // namespace lablog
