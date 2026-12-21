#pragma once

#include <atomic>
#include <barrier>
#include <cstddef>
#include <functional>
#include <thread>
#include <vector>

#include "wavebench/errors.hpp"

namespace wavebench {

using field_fn = std::function<double(double x, double y)>;

struct config {
  std::size_t grid_w = 256;
  std::size_t grid_h = 256;
  double rho = 0.5;
  double gamma = 0.0;
  field_fn initial;
  field_fn initial_prev;
  std::size_t threads = 4;   // W = 0: фиксированно 4
  std::size_t area_rows = 2;  // G = 1: прямоугольные блоки (шахматка 2x2)
  std::size_t area_cols = 2;
  int boundary = 0;  // T: 0 — жёсткая заделка, 1 — отражающие, 2 — периодические
};

class bench {
 public:
  explicit bench(config cfg);

  void run(std::size_t max_steps);
  void stop();

  const std::vector<double>& field() const noexcept { return u_curr_; }
  const std::vector<double>& prev_field() const noexcept { return u_prev_; }
  const std::vector<double>& next_field() const noexcept { return u_next_; }
  std::size_t steps_done() const noexcept { return steps_done_; }
  std::size_t grid_w() const noexcept { return cfg_.grid_w; }
  std::size_t grid_h() const noexcept { return cfg_.grid_h; }

  struct metrics {
    std::size_t steps;
    std::size_t threads;
  };
  metrics stats() const;

 private:
  config cfg_;
  std::vector<double> u_curr_;
  std::vector<double> u_prev_;
  std::vector<double> u_next_;
  std::size_t steps_done_ = 0;
  std::atomic<bool> stop_{false};

  void validate() const;
  void step_serial();
  void step_parallel(std::size_t max_steps);
  void compute_area(std::size_t area_row, std::size_t area_col);
};

}  // namespace wavebench
