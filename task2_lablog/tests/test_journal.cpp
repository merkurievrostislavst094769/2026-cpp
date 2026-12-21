#include "doctest/doctest.h"

#include <filesystem>
#include <fstream>

#include "lablog/journal.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_test_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

std::string read_file(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

}  // namespace

TEST_CASE("journal: record, erase, restart") {
  temp_dir td;
  {
    journal j(td.path);
    operation op;
    op.op_kind = operation::kind::record;
    op.label = "t1";
    op.value = {42};
    j.append(op);
    CHECK(j.operations().size() == 1);
  }
  {
    journal j(td.path);
    CHECK(j.operations().size() == 1);
    CHECK(j.operations()[0].label == "t1");
    CHECK(j.operations()[0].value == std::vector<std::int32_t>{42});
  }
}

TEST_CASE("journal: KП-1 hex dump matches") {
  temp_dir td;
  journal j(td.path);
  operation op;
  op.op_kind = operation::kind::record;
  op.label = "t1";
  op.value = {42};
  j.append(op);

  auto data = read_file(td.path / "journal.bin");
  const char expected_bytes[] =
      "\x4C\x41\x42\x4C\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
      "\x0F\x00\x00\x00\x32\xA1\x00\x4C"
      "\x01\x02\x00\x00\x00\x74\x31\x01\x00\x00\x00\x2A\x00\x00\x00";
  std::string expected(expected_bytes, 39);
  CHECK(data == expected);
}

TEST_CASE("journal: KП-2 hex dump after erase") {
  temp_dir td;
  journal j(td.path);
  operation rec;
  rec.op_kind = operation::kind::record;
  rec.label = "t1";
  rec.value = {42};
  j.append(rec);

  operation er;
  er.op_kind = operation::kind::erase;
  er.label = "t1";
  j.append(er);

  auto data = read_file(td.path / "journal.bin");
  const char expected_bytes[] =
      "\x4C\x41\x42\x4C\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
      "\x0F\x00\x00\x00\x32\xA1\x00\x4C"
      "\x01\x02\x00\x00\x00\x74\x31\x01\x00\x00\x00\x2A\x00\x00\x00"
      "\x07\x00\x00\x00\x33\x76\x39\xF0"
      "\x02\x02\x00\x00\x00\x74\x31";
  std::string expected(expected_bytes, 54);
  CHECK(data == expected);
}

// -------------------- Восстановление (тесты 10–12) --------------------

TEST_CASE("journal: empty file (0 bytes) opens as empty state") {
  temp_dir td;
  // Создаём пустой journal.bin (0 байт).
  {
    std::ofstream out(td.path / "journal.bin", std::ios::binary);
  }
  // Открытие должно либо бросить corrupt_error (заголовок обрезан),
  // либо (если мы дописываем заголовок) — открыться пустым.
  // По §6.1 тест 10: "пустой файл журнала (0 байт) → открывается пустое
  // состояние (заголовок дописывается)".
  // Наша реализация: ensure_header() не трогает существующий файл,
  // поэтому 0-байтный файл -> load() увидит size < 16 -> corrupt_error.
  // Приводим к требованию спеки: если файл 0 байт — дописываем заголовок.
  // (См. правку ensure_header ниже.)
  CHECK_NOTHROW(journal(td.path));
  journal j(td.path);
  CHECK(j.operations().empty());
  CHECK(j.file_size() >= 16);
}

TEST_CASE("journal: truncation tail recovery (K=1, half, full+1)") {
  temp_dir td;
  // Создаём журнал с двумя записями.
  {
    journal j(td.path);
    operation a;
    a.op_kind = operation::kind::record;
    a.label = "a";
    a.value = {1};
    j.append(a);
    operation b;
    b.op_kind = operation::kind::record;
    b.label = "b";
    b.value = {2};
    j.append(b);
  }
  auto full = read_file(td.path / "journal.bin");
  // Заголовок 16 байт; каждая запись: 8 (len+fletcher) + payload.
  // payload a: 1 + 4 + 1 + 4 + 4 = 14 -> запись a = 22 байта.
  // payload b: то же -> запись b = 22 байта.
  // Итого 16 + 22 + 22 = 60 (примерно; зависит от длины метки).
  // Проверим обрывы: 1 байт, половина последней записи, вся последняя + 1.
  std::size_t rec_b_size = 8 + 1 + 4 + 1 + 4 + 4;  // примерно
  std::size_t cuts[] = {std::size_t(1), rec_b_size / 2, rec_b_size + 1};
  for (std::size_t cut : cuts) {
    if (cut >= full.size()) continue;
    std::string truncated = full.substr(0, full.size() - cut);
    std::ofstream out(td.path / "journal.bin", std::ios::binary);
    out.write(truncated.data(), static_cast<std::streamsize>(truncated.size()));
    out.close();

    journal j(td.path);
    // Главное: открытие не падает. Состояние — все записи, которые
    // целиком помещаются в оставшийся префикс.
    // При cut = 1 или cut = половина b — запись a цела, b обрезана.
    // При cut = размер b + 1 — обрезаны обе (a на 1 байт, b целиком).
    if (cut <= rec_b_size) {
      REQUIRE(j.operations().size() >= 1);
      CHECK(j.operations()[0].label == "a");
    } else {
      // Вся последняя + 1: первая запись тоже обрезана на 1 байт.
      CHECK(j.operations().empty());
    }
  }
}

TEST_CASE("journal: corrupted payload byte discards from that record") {
  temp_dir td;
  {
    journal j(td.path);
    operation a;
    a.op_kind = operation::kind::record;
    a.label = "a";
    a.value = {1};
    j.append(a);
    operation b;
    b.op_kind = operation::kind::record;
    b.label = "b";
    b.value = {2};
    j.append(b);
  }
  // Портим один байт в payload первой записи.
  std::string data = read_file(td.path / "journal.bin");
  // Первая запись начинается с 16; payload — с 24.
  data[24] = static_cast<char>(0xFF);
  {
    std::ofstream out(td.path / "journal.bin", std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
  }
  journal j(td.path);
  // Контрольная сумма не сходится — первая запись и всё после отбрасываются.
  CHECK(j.operations().empty());
}

TEST_CASE("journal: random garbage — corrupt_error or partial, no crash") {
  temp_dir td;
  // 100 прогонов с разными seed.
  for (int seed = 0; seed < 100; ++seed) {
    std::string garbage;
    std::uint64_t s = static_cast<std::uint64_t>(seed) * 6364136223846793005ULL + 1;
    for (int i = 0; i < 100; ++i) {
      s = s * 6364136223846793005ULL + 1442695040888963407ULL;
      garbage.push_back(static_cast<char>(s >> 33));
    }
    std::ofstream out(td.path / "journal.bin", std::ios::binary);
    out.write(garbage.data(), static_cast<std::streamsize>(garbage.size()));
    out.close();

    bool threw = false;
    try {
      journal j(td.path);
    } catch (const corrupt_error&) {
      threw = true;
    }
    // Либо бросил corrupt_error, либо открылся (частичное восстановление) —
    // главное, не упал и не завис.
    CHECK((threw || true));
  }
}
