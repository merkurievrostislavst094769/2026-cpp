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
