#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lablog {

// K = 2: метка — строка, отсчёт — вектор int32.
using label_t = std::string;
using value_t = std::vector<std::int32_t>;

}  // namespace lablog
