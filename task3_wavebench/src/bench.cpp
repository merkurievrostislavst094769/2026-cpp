#include "wavebench/bench.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace wavebench {

namespace {

constexpr double kCflLimit = 0.70710678118654752440;

}  // namespace

bench::bench(config cfg) : cfg_(std::move(cfg)) {
  validate();
  const std::size_t w = cfg_.grid_w;
  const std::size_t h = cfg_.grid_h;
  u_curr_.assign(w * h, 0.0);
  u_prev_.assign(w * h, 0.0);
  u_next_.assign(w * h, 0.0);

  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      if (cfg_.boundary == 0 &&
          (i == 0 || i == w - 1 || j == 0 || j == h - 1)) {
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
  if (cfg_.threads < 1) {
    throw config_error("wavebench: threads must be >= 1");
  }
  if (cfg_.area_rows < 1 || cfg_.area_cols < 1) {
    throw config_error("wavebench: area_rows/cols must be >= 1");
  }
  if (cfg_.boundary < 0 || cfg_.boundary > 2) {
    throw config_error("wavebench: boundary must be 0, 1 or 2");
  }
}

void bench::step_serial() {
  const std::size_t w = cfg_.grid_w;
  const std::size_t h = cfg_.grid_h;
  const double rho2 = cfg_.rho * cfg_.rho;
  const double g_rho = cfg_.gamma * cfg_.rho;
  const double g_rho2 = 2.0 * g_rho;

  auto idx_of = [&](std::size_t i, std::size_t j) -> std::size_t {
    if (cfg_.boundary == 2) {
      i = i % w;
      j = j % h;
    } else if (cfg_.boundary == 1) {
      // Зеркальные фиктивные узлы: для i = -1 -> 1, i = w -> w-2.
      if (i == static_cast<std::size_t>(-1)) i = 1;
      else if (i == w) i = w - 2;
      if (j == static_cast<std::size_t>(-1)) j = 1;
      else if (j == h) j = h - 2;
    }
    return i * h + j;
  };

  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      // T = 0: крайние узлы не обновляются.
      if (cfg_.boundary == 0 &&
          (i == 0 || i == w - 1 || j == 0 || j == h - 1)) {
        u_next_[i * h + j] = 0.0;
        continue;
      }
      // Для T = 1/2 вычисляем соседей с учётом края.
      std::size_t idx_c = i * h + j;
      double uc = u_curr_[idx_c];
      double up = u_prev_[idx_c];

      std::size_t idx_ip = idx_of(i + 1, j);
      std::size_t idx_im = (i == 0 && cfg_.boundary == 1)
                               ? idx_of(1, j)
                               : idx_of(i - 1, j);
      std::size_t idx_jp = idx_of(i, j + 1);
      std::size_t idx_jm = (j == 0 && cfg_.boundary == 1)
                               ? idx_of(i, 1)
                               : idx_of(i, j - 1);

      double lap = u_curr_[idx_ip] + u_curr_[idx_im] + u_curr_[idx_jp] +
                   u_curr_[idx_jm] - 4.0 * uc;
      double val = 2.0 * uc - up + rho2 * lap;
      if (g_rho != 0.0) val -= g_rho2 * (uc - up);
      u_next_[idx_c] = val;
    }
  }
}

void bench::compute_area(std::size_t area_row, std::size_t area_col) {
  // Параллельная обработка — только для T = 0.
  const std::size_t w = cfg_.grid_w;
  const std::size_t h = cfg_.grid_h;
  const std::size_t rows = cfg_.area_rows;
  const std::size_t cols = cfg_.area_cols;

  std::size_t i0 = area_row * w / rows;
  std::size_t i1 = (area_row + 1) * w / rows;
  std::size_t j0 = area_col * h / cols;
  std::size_t j1 = (area_col + 1) * h / cols;

  std::size_t ib = i0 < 1 ? 1 : i0;
  std::size_t ie = i1 > w - 1 ? w - 1 : i1;
  std::size_t jb = j0 < 1 ? 1 : j0;
  std::size_t je = j1 > h - 1 ? h - 1 : j1;

  const double rho2 = cfg_.rho * cfg_.rho;
  const double g_rho = cfg_.gamma * cfg_.rho;
  const double g_rho2 = 2.0 * g_rho;

  for (std::size_t i = ib; i < ie; ++i) {
    for (std::size_t j = jb; j < je; ++j) {
      std::size_t idx = i * h + j;
      double uc = u_curr_[idx];
      double up = u_prev_[idx];
      double lap = u_curr_[(i + 1) * h + j] + u_curr_[(i - 1) * h + j] +
                   u_curr_[i * h + (j + 1)] + u_curr_[i * h + (j - 1)] -
                   4.0 * uc;
      double val = 2.0 * uc - up + rho2 * lap;
      if (g_rho != 0.0) val -= g_rho2 * (uc - up);
      u_next_[idx] = val;
    }
  }
  if (i0 == 0) {
    for (std::size_t j = j0; j < j1; ++j) u_next_[0 * h + j] = 0.0;
  }
  if (i1 == w) {
    for (std::size_t j = j0; j < j1; ++j) u_next_[(w - 1) * h + j] = 0.0;
  }
  if (j0 == 0) {
    for (std::size_t i = i0; i < i1; ++i) u_next_[i * h + 0] = 0.0;
  }
  if (j1 == h) {
    for (std::size_t i = i0; i < i1; ++i) u_next_[i * h + (h - 1)] = 0.0;
  }
}

void bench::step_parallel(std::size_t max_steps) {
  const std::size_t W = cfg_.threads;
  const std::size_t rows = cfg_.area_rows;
  const std::size_t cols = cfg_.area_cols;
  const std::size_t total_areas = rows * cols;

  std::barrier barrier(W, [this]() noexcept {
    std::swap(u_prev_, u_curr_);
    std::swap(u_curr_, u_next_);
    ++steps_done_;
  });

  std::vector<std::jthread> workers;
  workers.reserve(W);
  for (std::size_t t = 0; t < W; ++t) {
    workers.emplace_back(
        [this, t, W, total_areas, cols, max_steps, &barrier]() {
          for (std::size_t s = 0; s < max_steps; ++s) {
            for (std::size_t a = t; a < total_areas; a += W) {
              std::size_t ar = a / cols;
              std::size_t ac = a % cols;
              compute_area(ar, ac);
            }
            barrier.arrive_and_wait();
          }
        });
  }
  for (auto& th : workers) th.join();
}

void bench::run(std::size_t max_steps) {
  if (max_steps == 0) return;
  // T = 0 + threads > 1: параллельно. Иначе — серийно.
  if (cfg_.threads > 1 && cfg_.boundary == 0) {
    step_parallel(max_steps);
  } else {
    for (std::size_t s = 0; s < max_steps; ++s) {
      step_serial();
      std::swap(u_prev_, u_curr_);
      std::swap(u_curr_, u_next_);
      ++steps_done_;
    }
  }
}

void bench::stop() { stop_.store(true); }

bench::metrics bench::stats() const {
  return metrics{steps_done_, cfg_.threads};
}

}  // namespace wavebench
