#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "jilog/node.hpp"

using jilog::node;
using jilog::type_error;

TEST_CASE("test 24: deep copy does not affect original") {
  std::vector<node> list;
  list.push_back(node(std::int64_t(1)));
  list.push_back(node(std::int64_t(2)));
  node original(list);

  node copy = original;
  copy = node(std::int64_t(42));

  CHECK(original.get_kind() == node::kind::list);
  CHECK(original[0].as_int() == 1);
  CHECK(original[1].as_int() == 2);
}

TEST_CASE("test 25: moved-from node is valid (blank-like)") {
  node original(std::int64_t(7));
  CHECK(original.get_kind() == node::kind::number);

  node moved(std::move(original));
  CHECK(moved.get_kind() == node::kind::number);
  CHECK(moved.as_int() == 7);

  CHECK(original.get_kind() == node::kind::blank);
  CHECK_THROWS_AS(original.as_int(), type_error);
}

TEST_CASE("test 26: operator[] out of range and wrong type") {
  std::vector<node> list;
  list.push_back(node(std::int64_t(1)));
  node lst(list);

  CHECK_THROWS_AS(lst[1], type_error);
  CHECK_THROWS_AS(node(std::int64_t(1)).as_flag(), type_error);
  CHECK_THROWS_AS(node(std::int64_t(1))[std::size_t(0)], type_error);

  std::vector<std::pair<std::string, node>> entries;
  entries.emplace_back("a", node(std::int64_t(1)));
  node table = node::make_table(std::move(entries));
  CHECK_THROWS_AS(table["missing"], type_error);
  CHECK_THROWS_AS(lst["a"], type_error);
}

TEST_CASE("test 27: operator== is deep and order-sensitive for tables") {
  CHECK(node(std::int64_t(1)) == node(std::int64_t(1)));
  CHECK(node(std::int64_t(1)) != node(std::int64_t(2)));
  CHECK(node(std::int64_t(1)) != node(1.0));

  std::vector<std::pair<std::string, node>> a;
  a.emplace_back("x", node(std::int64_t(1)));
  a.emplace_back("y", node(std::int64_t(2)));
  node table_a = node::make_table(std::move(a));

  std::vector<std::pair<std::string, node>> b;
  b.emplace_back("y", node(std::int64_t(2)));
  b.emplace_back("x", node(std::int64_t(1)));
  node table_b = node::make_table(std::move(b));

  CHECK(table_a != table_b);
}
