#pragma once

#include <cstddef>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "lablog/errors.hpp"
#include "lablog/journal.hpp"
#include "lablog/types.hpp"

namespace lablog {

struct config {
  std::size_t ram_limit = 1024 * 1024;
  // Тестовый хук: если > 0, append обрывает запись после N байт
  // и бросает io_error (для краш-инъекции §6.3).
  std::size_t fail_after_bytes = 0;
};

class logger {
 public:
  explicit logger(std::filesystem::path dir, config cfg = {});

  std::optional<value_t> record(const label_t& label, const value_t& value);
  std::optional<value_t> read(const label_t& label) const;
  std::optional<value_t> erase(const label_t& label);

  std::size_t size() const;
  std::size_t journal_size() const { return journal_.file_size(); }

  void summary();
  void compact();

  class iterator {
   public:
    using value_type = std::pair<label_t, value_t>;
    using difference_type = std::ptrdiff_t;
    using pointer = const value_type*;
    using reference = const value_type&;
    using iterator_category = std::forward_iterator_tag;

    iterator() = default;

    reference operator*() const;
    pointer operator->() const;
    iterator& operator++();
    iterator operator++(int);
    bool operator==(const iterator& other) const;
    bool operator!=(const iterator& other) const;

   private:
    friend class logger;
    iterator(const logger* owner, std::shared_ptr<std::vector<label_t>> labels,
             std::size_t index)
        : owner_(owner), labels_(std::move(labels)), index_(index) {}

    const logger* owner_ = nullptr;
    std::shared_ptr<std::vector<label_t>> labels_;
    std::size_t index_ = 0;
    mutable value_type cached_;
  };

  iterator begin() const;
  iterator end() const;

  iterator begin_with_prefix(const std::string& prefix) const;
  iterator end_with_prefix(const std::string& prefix) const;

  const std::filesystem::path& dir() const noexcept { return dir_; }

 private:
  std::filesystem::path dir_;
  config cfg_;
  journal journal_;
  std::map<label_t, value_t> mem_;
  std::list<label_t> lru_;
  std::map<label_t, std::list<label_t>::iterator> lru_index_;

  void apply_operation(const operation& op);
  void touch(const label_t& label);
  void evict_if_needed();
  std::optional<value_t> read_from_disk(const label_t& label) const;
  std::vector<label_t> collect_labels() const;
};

}  // namespace lablog
