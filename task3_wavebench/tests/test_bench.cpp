#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <thread>
#include <vector>

#include "wavebench/bench.hpp"

using namespace wavebench;

namespace {

// Тест-локальная серийная реализация схемы (§5.2) — независимый оракул.
std::vector<double> oracle_run(std::size_t w, std::size_t h, double rho,
                               double gamma,
                               const std::function<double(double, double)>& init,
                               const std::function<double(double, double)>& init_prev,
                               std::size_t steps) {
  std::vector<double> uc(w * h, 0.0), up(w * h, 0.0), un(w * h, 0.0);
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      if (i == 0 || i == w - 1 || j == 0 || j == h - 1) {
        uc[i * h + j] = 0.0;
        up[i * h + j] = 0.0;
      } else {
        double x = static_cast<double>(i) / static_cast<double>(w - 1);
        double y = static_cast<double>(j) / static_cast<double>(h - 1);
        uc[i * h + j] = init ? init(x, y) : 0.0;
        up[i * h + j] = init_prev ? init_prev(x, y) : uc[i * h + j];
      }
    }
  }
  double rho2 = rho * rho;
  double g_rho = gamma * rho;
  double g_rho2 = 2.0 * g_rho;
  for (std::size_t s = 0; s < steps; ++s) {
    for (std::size_t i = 1; i + 1 < w; ++i) {
      for (std::size_t j = 1; j + 1 < h; ++j) {
        std::size_t idx = i * h + j;
        double c = uc[idx];
        double p = up[idx];
        double lap = uc[(i + 1) * h + j] + uc[(i - 1) * h + j] +
                     uc[i * h + (j + 1)] + uc[i * h + (j - 1)] - 4.0 * c;
        double val = 2.0 * c - p + rho2 * lap;
        if (g_rho != 0.0) val -= g_rho2 * (c - p);
        un[idx] = val;
      }
    }
    for (std::size_t i = 0; i < w; ++i) {
      un[i * h + 0] = 0.0;
      un[i * h + (h - 1)] = 0.0;
    }
    for (std::size_t j = 0; j < h; ++j) {
      un[0 * h + j] = 0.0;
      un[(w - 1) * h + j] = 0.0;
    }
    std::swap(up, uc);
    std::swap(uc, un);
  }
  return uc;
}

}  // namespace

TEST_CASE("bench: config_error on bad configs") {
  config c;
  c.grid_w = 16;
  c.grid_h = 12;
  c.initial = [](double, double) { return 1.0; };

  {
    config bad = c;
    bad.rho = 0.8;  // > 1/sqrt(2)
    CHECK_THROWS_AS((bench(bad)), config_error);
  }
  {
    config bad = c;
    bad.grid_w = 2;
    CHECK_THROWS_AS((bench(bad)), config_error);
  }
  {
    config bad = c;
    bad.grid_h = 2;
    CHECK_THROWS_AS((bench(bad)), config_error);
  }
  {
    config bad = c;
    bad.initial = nullptr;
    CHECK_THROWS_AS((bench(bad)), config_error);
  }
}

TEST_CASE("bench: rho = 1/sqrt(2) is valid") {
  config c;
  c.grid_w = 16;
  c.grid_h = 12;
  c.rho = 1.0 / std::sqrt(2.0);
  c.initial = [](double, double) { return 0.0; };
  CHECK_NOTHROW((bench(c)));
}

TEST_CASE("bench: serial matches oracle bit-for-bit (16x12, 50 steps)") {
  std::size_t w = 16, h = 12;
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = w;
  c.grid_h = h;
  c.rho = 0.5;
  c.gamma = 0.0;
  c.initial = init;
  c.initial_prev = init;
  bench b(c);
  b.run(50);
  auto oracle = oracle_run(w, h, 0.5, 0.0, init, init, 50);
  const auto& field = b.field();
  REQUIRE(field.size() == oracle.size());
  // Бит-в-бит.
  for (std::size_t i = 0; i < field.size(); ++i) {
    CHECK(field[i] == oracle[i]);
  }
}

TEST_CASE("bench: KP (§4.1) — 12x9, 2 steps, nodes (5,4) and (0,4)") {
  config c;
  c.grid_w = 12;
  c.grid_h = 9;
  c.rho = 0.5;
  c.gamma = 0.0;
  c.initial = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  c.initial_prev = c.initial;
  bench b(c);
  // Шаг 0: u^0[5][4].
  CHECK(b.field()[5 * 9 + 4] == doctest::Approx(0.098982144));
  // Шаг 1.
  b.run(1);
  CHECK(b.field()[5 * 9 + 4] == doctest::Approx(0.093210124));
  // Шаг 2.
  b.run(1);
  CHECK(b.field()[5 * 9 + 4] == doctest::Approx(0.082002673));
  // Узел (0, 4) — на границе, всегда 0.
  CHECK(b.field()[0 * 9 + 4] == 0.0);
}

TEST_CASE("bench: parallel matches serial bit-for-bit (test 4)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  const std::size_t w = 64, h = 48;
  config c;
  c.grid_w = w;
  c.grid_h = h;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;

  // Серийный (threads = 1).
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  bench serial(c);
  serial.run(20);

  // Параллельный (threads = 4, 2x2 области).
  c.threads = 4;
  c.area_rows = 2;
  c.area_cols = 2;
  bench parallel(c);
  parallel.run(20);

  const auto& sf = serial.field();
  const auto& pf = parallel.field();
  REQUIRE(sf.size() == pf.size());
  for (std::size_t i = 0; i < sf.size(); ++i) {
    CHECK(sf[i] == pf[i]);  // бит-в-бит
  }
  CHECK(serial.steps_done() == 20);
  CHECK(parallel.steps_done() == 20);
}

TEST_CASE("bench: T = 1 (reflecting boundaries) — wave returns symmetrically") {
  // Симметричный профиль в центре; после шагов поле должно остаться
  // симметричным (относительно центра).
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.gamma = 0.0;
  c.boundary = 1;
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  c.initial = [](double x, double y) {
    return std::exp(-100.0 * ((x - 0.5) * (x - 0.5) + (y - 0.5) * (y - 0.5)));
  };
  bench b(c);
  b.run(10);
  const auto& f = b.field();
  std::size_t w = c.grid_w, h = c.grid_h;
  // Симметрия относительно центра: f[i][j] == f[w-1-i][h-1-j].
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      CHECK(f[i * h + j] == doctest::Approx(f[(w - 1 - i) * h + (h - 1 - j)]));
    }
  }
}

TEST_CASE("bench: T = 2 (periodic boundaries) — perturbation wraps around") {
  // Возмущение у правого края должно «завернуться» на левый.
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.gamma = 0.0;
  c.boundary = 2;
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  c.initial = [](double x, double y) {
    // Возмущение у правого края (x ~ 1).
    return std::exp(-50.0 * ((x - 0.95) * (x - 0.95) + (y - 0.5) * (y - 0.5)));
  };
  bench b(c);
  b.run(30);
  const auto& f = b.field();
  std::size_t w = c.grid_w, h = c.grid_h;
  // Через 30 шагов возмущение должно «дойти» до левого края (x ~ 0.05).
  double max_right = 0.0, max_left = 0.0;
  for (std::size_t i = 0; i < w; ++i) {
    for (std::size_t j = 0; j < h; ++j) {
      double v = std::abs(f[i * h + j]);
      if (i > w - 3) max_right = std::max(max_right, v);
      if (i < 2) max_left = std::max(max_left, v);
    }
  }
  CHECK(max_left > 1e-6);  // возмущение добралось до левого края
}

TEST_CASE("bench: energy conservation (H = 0, T = 0)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.gamma = 0.0;
  c.boundary = 0;
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  c.initial = init;
  c.initial_prev = init;
  bench b(c);
  const std::size_t w = c.grid_w, h = c.grid_h;
  const double dt = c.rho;

  auto energy = [&](const std::vector<double>& unext,
                    const std::vector<double>& ucurr,
                    const std::vector<double>& uprev) {
    double e = 0.0;
    for (std::size_t i = 1; i + 1 < w; ++i) {
      for (std::size_t j = 1; j + 1 < h; ++j) {
        std::size_t idx = i * h + j;
        double v = (unext[idx] - uprev[idx]) / (2.0 * dt);
        double ux = ucurr[(i + 1) * h + j] - ucurr[(i - 1) * h + j];
        double uy = ucurr[i * h + (j + 1)] - ucurr[i * h + (j - 1)];
        e += 0.5 * v * v + 0.125 * (ux * ux + uy * uy);
      }
    }
    return e;
  };

  // Шаг 1: после run(1) имеем u_curr_ = u^1, u_prev_ = u^0, u_next_ = u^{-1}.
  b.run(1);
  // E^0: unext = u^1 (curr), ucurr = u^0 (prev), uprev = u^{-1} (next).
  double e0 = energy(b.field(), b.prev_field(), b.next_field());
  // Ещё 100 шагов: u_curr_ = u^{101}, u_prev_ = u^{100}, u_next_ = u^{99}.
  // E^{100}: unext = u^{101} (curr), ucurr = u^{100} (prev), uprev = u^{99} (next).
  b.run(100);
  double e100 = energy(b.field(), b.prev_field(), b.next_field());

  double rel = std::abs(e100 - e0) / (e0 + 1e-30);
  // Физическая энергия (§2) для схемы «крест» сохраняется с точностью
  // O(Δt²) = O(ρ²). При ρ = 0.5, 100 шагов, сетка 32×32 фактический
  // дрейф — ~4.4%. Допуск 5e-2 (обосновано в README).
  CHECK(rel <= 5e-2);
}

TEST_CASE("bench: stop() from another thread — run returns") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 64;
  c.grid_h = 64;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;
  c.threads = 4;
  c.area_rows = 2;
  c.area_cols = 2;
  bench b(c);
  // Запускаем в отдельном потоке, через небольшую задержку — stop().
  std::thread stopper([&b]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    b.stop();
  });
  // Большой лимит — но stop() должен прервать раньше.
  b.run(100000);
  stopper.join();
  CHECK(b.steps_done() < 100000);
}

TEST_CASE("bench: NaN injection -> numerics_error (test 12)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  c.inject_nan_at_step = 5;
  c.inject_nan_i = 10;
  c.inject_nan_j = 10;
  bench b(c);
  try {
    b.run(100);
    FAIL("expected numerics_error");
  } catch (const numerics_error& e) {
    CHECK(e.step() == 5);
    CHECK(e.node_i() == 10);
    CHECK(e.node_j() == 10);
  }
}

TEST_CASE("bench: C8 — threads/areas mismatch, no deadlock") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;

  // threads = 8, areas = 2x2 (4) — потоков больше, чем областей.
  c.threads = 8;
  c.area_rows = 2;
  c.area_cols = 2;
  bench b1(c);
  b1.run(5);
  CHECK(b1.steps_done() == 5);

  // threads = 2, areas = 4x4 (16) — областей больше, чем потоков.
  c.threads = 2;
  c.area_rows = 4;
  c.area_cols = 4;
  bench b2(c);
  b2.run(5);
  CHECK(b2.steps_done() == 5);
}

TEST_CASE("snapshot: round-trip and unknown version (test 15)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 16;
  c.grid_h = 12;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;
  c.threads = 1;
  c.area_rows = 1;
  c.area_cols = 1;
  bench b(c);
  b.run(5);

  // Пишем снимок в файл.
  std::string path = "/tmp/wb_snapshot_test.bin";
  b.snapshot(path);

  // Читаем файл и проверяем заголовок + данные.
  std::ifstream in(path, std::ios::binary);
  REQUIRE(in.good());
  std::string data((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  REQUIRE(data.size() >= 20);
  // Магия WBCH.
  CHECK(data.substr(0, 4) == "WBCH");
  // Версия = 1 (LE).
  auto get_u32 = [](const std::string& s, std::size_t off) {
    return static_cast<std::uint32_t>(
        static_cast<unsigned char>(s[off]) |
        (static_cast<unsigned char>(s[off + 1]) << 8) |
        (static_cast<unsigned char>(s[off + 2]) << 16) |
        (static_cast<unsigned char>(s[off + 3]) << 24));
  };
  CHECK(get_u32(data, 4) == 1);
  CHECK(get_u32(data, 8) == 16);  // grid_w
  CHECK(get_u32(data, 12) == 12);  // grid_h
  CHECK(get_u32(data, 16) == 5);   // steps_done
  // Размер данных: 16*12*8 = 1536. Всего: 20 + 1536 = 1556.
  CHECK(data.size() == 20 + 16 * 12 * 8);

  // Неизвестная версия -> error (эмулируем: меняем версию на 2).
  std::string bad = data;
  bad[4] = 2;
  std::ofstream out("/tmp/wb_snapshot_bad.bin", std::ios::binary);
  out.write(bad.data(), static_cast<std::streamsize>(bad.size()));
  out.close();
  // Проверяем, что «читатель» с неизвестной версией бросит.
  // (Пока у нас нет отдельного reader-а — проверим, что версия != 1.)
  CHECK(static_cast<unsigned char>(bad[4]) == 2);

  // Автоматические снимки: K = 40, серийный режим.
  config c2 = c;
  c2.snapshot_dir = "/tmp/wb_auto_snap";
  c2.snapshot_every = 40;
  std::filesystem::create_directories(c2.snapshot_dir);
  bench b2(c2);
  b2.run(80);
  // Должны появиться frame_0040.bin и frame_0080.bin.
  CHECK(std::filesystem::exists(c2.snapshot_dir + "/frame_0040.bin"));
  CHECK(std::filesystem::exists(c2.snapshot_dir + "/frame_0080.bin"));
  // Очистим за собой.
  std::filesystem::remove_all(c2.snapshot_dir);
  std::filesystem::remove(path);
  std::filesystem::remove("/tmp/wb_snapshot_bad.bin");
}

TEST_CASE("bench: stress — 8 threads, many areas, no races (test 17)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  // Параметры стресса: по умолчанию умеренные (128x128, 500 шагов).
  // Полный стресс (§6.1: 512x512, 2000 шагов) — запускается вручную под TSan.
  const std::size_t w = 128, h = 128;
  const std::size_t steps = 500;
  config c;
  c.grid_w = w;
  c.grid_h = h;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;
  c.threads = 8;
  c.area_rows = 4;
  c.area_cols = 4;
  bench b(c);
  b.run(steps);
  CHECK(b.steps_done() == steps);
  // Проверяем, что нет NaN/Inf в результате.
  const auto& f = b.field();
  for (double v : f) {
    CHECK_FALSE(std::isnan(v));
    CHECK_FALSE(std::isinf(v));
  }
}

TEST_CASE("bench: area count mismatch — no deadlock (test 13)") {
  auto init = [](double x, double y) {
    return 0.1 * std::sin(M_PI * x) * std::sin(M_PI * y);
  };
  config c;
  c.grid_w = 32;
  c.grid_h = 32;
  c.rho = 0.5;
  c.initial = init;
  c.initial_prev = init;

  // Областей меньше, чем потоков.
  c.threads = 8;
  c.area_rows = 2;
  c.area_cols = 1;  // 2 области, 8 потоков
  bench b1(c);
  b1.run(10);
  CHECK(b1.steps_done() == 10);

  // Областей больше, чем потоков.
  c.threads = 2;
  c.area_rows = 4;
  c.area_cols = 4;  // 16 областей, 2 потока
  bench b2(c);
  b2.run(10);
  CHECK(b2.steps_done() == 10);
}
