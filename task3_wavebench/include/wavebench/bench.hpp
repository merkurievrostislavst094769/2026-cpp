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
  std::size_t threads = 4;
  std::size_t area_rows = 2;
  std::size_t area_cols = 2;
  int boundary = 0;  // T: 0 — жёсткая заделка, 1 — отражающие, 2 — периодические
  // Тестовый хук для инъекции NaN (тест 12): если > 0, на указанном шаге
  // в узле (nan_i, nan_j) подставляется NaN.
  std::size_t inject_nan_at_step = 0;
  std::size_t inject_nan_i = 0;
  std::size_t inject_nan_j = 0;
  // Каталог для автоматических снимков (пусто — не делать).
  std::string snapshot_dir;
  std::size_t snapshot_every = 40;  // K = 40
};

class bench {
 public:
  explicit bench(config cfg);

  void run(std::size_t max_steps);
  void stop();

  const std::vector<double>& field() const noexcept {
    return u_curr_;
  }
  const std::vector<double>& prev_field() const noexcept {
    return u_prev_;
  }
  const std::vector<double>& next_field() const noexcept {
    return u_next_;
  }
  std::size_t steps_done() const noexcept {
    return steps_done_;
  }
  std::size_t grid_w() const noexcept {
    return cfg_.grid_w;
  }
  std::size_t grid_h() const noexcept {
    return cfg_.grid_h;
  }

  // Снимок кадра (§3.4) в файл.
  void snapshot(const std::string& file) const;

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
  // Для аварии NaN.
  std::atomic<bool> nan_detected_{false};
  std::size_t nan_area_ = 0;
  std::size_t nan_step_ = 0;
  std::size_t nan_i_ = 0;
  std::size_t nan_j_ = 0;

  void validate() const;
  void step_serial();
  void step_parallel(std::size_t max_steps);
  void compute_area(std::size_t area_row, std::size_t area_col);
  void check_nan_after_step(std::size_t step);
};

}  // namespace wavebench
