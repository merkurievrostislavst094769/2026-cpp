#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace lablog {

std::uint32_t fletcher32(std::string_view data);

}  // namespace lablog
