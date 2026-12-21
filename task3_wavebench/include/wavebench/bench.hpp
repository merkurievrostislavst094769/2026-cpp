#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "wavebench/errors.hpp"

namespace wavebench {

using field_fn = std::function<double(double x, double y)>;

struct config {
  std::size_t grid_w = 256;
  std::size_t grid_h = 256;
  double rho = 0.5;
  double gamma = 0.0;  // H = 0 для V = 9
  field_fn initial;    // u^0
  field_fn initial_prev;  // u^{-1}; если пусто — используется initial
  // G = 1 (прямоугольные блоки), W = 0 (4 потока), S = 0 (только лимит шагов),
  // K = 40 (снимок каждые 40 шагов) — поля появятся в следующих этапах.
};

class bench {
 public:
  explicit bench(config cfg);

  // Блокирующий прогон до max_steps (в следующих этапах — с остановом S,
  // кнопкой stop(), аварией NaN).
  void run(std::size_t max_steps);

  // Кнопка «стоп»: кооперативный останов (в следующих этапах).
  void stop();

  // Текущий кадр (u^n) — копия.
  const std::vector<double>& field() const noexcept { return u_curr_; }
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
  std::vector<double> u_curr_;  // u^n
  std::vector<double> u_prev_;  // u^{n-1}
  std::vector<double> u_next_;  // u^{n+1} (буфер)
  std::size_t steps_done_ = 0;

  void validate() const;
  void step_serial();
};

}  // namespace wavebench
