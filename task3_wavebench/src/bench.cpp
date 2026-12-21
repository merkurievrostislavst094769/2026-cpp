#include "wavebench/bench.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace wavebench {

namespace {

constexpr double kCflLimit = 0.70710678118654752440;  // 1/sqrt(2)

}  // namespace

bench::bench(config cfg) : cfg_(std::move(cfg)) {
  validate();

  const std::size_t w = cfg_.grid_w;
  const std::size_t h = cfg_.grid_h;
  u_curr_.assign(w * h, 0.0);
  u_prev_.assign(w * h, 0.0);
  u_next_.assign(w * h, 0.0);

  // Заполняем u^0 и u^{-1}.
  // T = 0 (жёсткая заделка): крайние узлы = 0.
  // Для внутренних узлов: x = i/(w−1), y = j/(h−1).
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      if (i == 0 || i == w - 1 || j == 0 || j == h - 1) {
        u_curr_[i * h + j] = 0.0;
        u_prev_[i * h + j] = 0.0;
      } else {
        double x = static_cast<double>(i) / static_cast<double>(w - 1);
        double y = static_cast<double>(j) / static_cast<double>(h - 1);
        double u0 = cfg_.initial ? cfg_.initial(x, y) : 0.0;
        double um1 = cfg_.initial_prev ? cfg_.initial_prev(x, y) : u0;
        u_curr_[i * h + j] = u0;
        u_prev_[i * h + j] = um1;
      }
    }
  }
}

void bench::validate() const {
  if (cfg_.grid_w < 3 || cfg_.grid_h < 3) {
    throw config_error("wavebench: grid too small (need >= 3x3)");
  }
  if (!(cfg_.rho > 0.0) || cfg_.rho > kCflLimit) {
    throw config_error("wavebench: rho out of range (0 < rho <= 1/sqrt(2))");
  }
  if (!cfg_.initial) {
    throw config_error("wavebench: initial field is required");
  }
}

void bench::step_serial() {
  const std::size_t w = cfg_.grid_w;
  const std::size_t h = cfg_.grid_h;
  const double rho2 = cfg_.rho * cfg_.rho;
  const double g_rho = cfg_.gamma * cfg_.rho;
  const double g_rho2 = 2.0 * g_rho;

  // T = 0: крайние узлы не обновляются (остаются 0).
  // Внутренние: схема «крест».
  for (std::size_t i = 1; i + 1 < w; ++i) {
    for (std::size_t j = 1; j + 1 < h; ++j) {
      std::size_t idx = i * h + j;
      double uc = u_curr_[idx];
      double up = u_prev_[idx];
      double lap = u_curr_[(i + 1) * h + j] + u_curr_[(i - 1) * h + j] +
                   u_curr_[i * h + (j + 1)] + u_curr_[i * h + (j - 1)] -
                   4.0 * uc;
      double val = 2.0 * uc - up + rho2 * lap;
      if (g_rho != 0.0) {
        val -= g_rho2 * (uc - up);
      }
      u_next_[idx] = val;
    }
  }
  // Крайние узлы — 0 (T = 0).
  for (std::size_t i = 0; i < w; ++i) {
    u_next_[i * h + 0] = 0.0;
    u_next_[i * h + (h - 1)] = 0.0;
  }
  for (std::size_t j = 0; j < h; ++j) {
    u_next_[0 * h + j] = 0.0;
    u_next_[(w - 1) * h + j] = 0.0;
  }
}

void bench::run(std::size_t max_steps) {
  for (std::size_t s = 0; s < max_steps; ++s) {
    step_serial();
    std::swap(u_prev_, u_curr_);
    std::swap(u_curr_, u_next_);
    ++steps_done_;
  }
}

void bench::stop() {
  // Заглушка: в серийном прогоне кнопка не нужна.
}

bench::metrics bench::stats() const {
  return metrics{steps_done_, 1};
}

}  // namespace wavebench
