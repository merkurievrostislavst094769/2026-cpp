#include "lablog/journal.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <sstream>

#include "lablog/fletcher.hpp"

namespace lablog {

namespace {

constexpr unsigned char kMagic[4] = {'L', 'A', 'B', 'L'};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeaderSize = 16;

void put_u32(std::string& out, std::uint32_t v) {
  out.push_back(static_cast<char>(v & 0xFF));
  out.push_back(static_cast<char>((v >> 8) & 0xFF));
  out.push_back(static_cast<char>((v >> 16) & 0xFF));
  out.push_back(static_cast<char>((v >> 24) & 0xFF));
}

std::uint32_t get_u32(const unsigned char* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

void put_i32(std::string& out, std::int32_t v) {
  put_u32(out, static_cast<std::uint32_t>(v));
}

std::string encode_operation(const operation& op) {
  std::string payload;
  payload.push_back(op.op_kind == operation::kind::record ? '\x01' : '\x02');
  // K = 2: метка — строка (u32 длина + байты).
  put_u32(payload, static_cast<std::uint32_t>(op.label.size()));
  payload += op.label;
  if (op.op_kind == operation::kind::record) {
    // K = 2: отсчёт — вектор int32 (u32 число + i32 LE).
    put_u32(payload, static_cast<std::uint32_t>(op.value.size()));
    for (std::int32_t v : op.value) put_i32(payload, v);
  }
  return payload;
}

// Разбор payload. Возвращает false, если payload невалиден
// (неизвестный код операции, обрыв и т.п.).
bool decode_operation(const std::string& payload, operation& out) {
  if (payload.empty()) return false;
  unsigned char code = static_cast<unsigned char>(payload[0]);
  std::size_t pos = 1;
  auto read_u32 = [&](std::uint32_t& v) -> bool {
    if (pos + 4 > payload.size()) return false;
    v = get_u32(reinterpret_cast<const unsigned char*>(payload.data() + pos));
    pos += 4;
    return true;
  };

  if (code == 0x01) {
    out.op_kind = operation::kind::record;
  } else if (code == 0x02) {
    out.op_kind = operation::kind::erase;
  } else {
    return false;
  }

  std::uint32_t label_len = 0;
  if (!read_u32(label_len)) return false;
  if (pos + label_len > payload.size()) return false;
  out.label.assign(payload.data() + pos, label_len);
  pos += label_len;

  if (out.op_kind == operation::kind::record) {
    std::uint32_t count = 0;
    if (!read_u32(count)) return false;
    if (count > (payload.size() - pos) / 4) return false;
    out.value.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      std::uint32_t raw = 0;
      if (!read_u32(raw)) return false;
      out.value[i] = static_cast<std::int32_t>(raw);
    }
  }
  return true;
}

}  // namespace

journal::journal(const std::filesystem::path& dir) : dir_(dir) {
  path_ = dir_ / "journal.bin";
  ensure_header();
  load();
}

void journal::ensure_header() {
  // Если файла нет — создаём с заголовком.
  // Если файл есть, но пустой (0 байт) — дописываем заголовок (§6.1 тест 10).
  if (std::filesystem::exists(path_)) {
    std::error_code ec;
    auto sz = std::filesystem::file_size(path_, ec);
    if (!ec && sz >= 16) return;  // заголовок уже есть
    // 0 байт или меньше 16 — перезапишем заголовком.
  }
  // Создаём/перезаписываем файл с заголовком.
  std::string header;
  header.append(reinterpret_cast<const char*>(kMagic), 4);
  put_u32(header, kVersion);
  header.append(8, '\0');
  std::ofstream out(path_, std::ios::binary);
  if (!out) {
    throw io_error("lablog: cannot create journal.bin", errno);
  }
  out.write(header.data(), static_cast<std::streamsize>(header.size()));
  out.flush();
  if (!out) {
    throw io_error("lablog: cannot write header", errno);
  }
}

void journal::load() {
  std::ifstream in(path_, std::ios::binary);
  if (!in) throw io_error("lablog: cannot open journal.bin", errno);
  std::string data((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  if (data.size() < kHeaderSize) {
    throw corrupt_error("lablog: journal header truncated", 0);
  }
  // Проверяем магию.
  for (int i = 0; i < 4; ++i) {
    if (static_cast<unsigned char>(data[i]) != kMagic[i]) {
      throw corrupt_error("lablog: bad magic", 0);
    }
  }
  std::uint32_t ver =
      get_u32(reinterpret_cast<const unsigned char*>(data.data() + 4));
  if (ver != kVersion) {
    throw unknown_version("lablog: unknown journal version", 4);
  }

  ops_.clear();
  valid_end_ = kHeaderSize;
  std::size_t pos = kHeaderSize;
  while (pos + 8 <= data.size()) {
    std::uint32_t len = get_u32(reinterpret_cast<const unsigned char*>(data.data() + pos));
    std::uint32_t stored_fletcher =
        get_u32(reinterpret_cast<const unsigned char*>(data.data() + pos + 4));
    std::size_t payload_pos = pos + 8;
    if (payload_pos + len > data.size()) {
      // Обрыв хвоста — штатная ситуация: останавливаемся.
      break;
    }
    std::string payload = data.substr(payload_pos, len);
    std::uint32_t calc = fletcher32(payload);
    if (calc != stored_fletcher) {
      // Повреждение в середине — отбрасываем эту и все следующие.
      break;
    }
    operation op;
    if (!decode_operation(payload, op)) {
      break;
    }
    ops_.push_back(std::move(op));
    pos = payload_pos + len;
    valid_end_ = pos;
  }
  // Хвост (если есть) не применяем — valid_end_ указывает конец валидной части.
}

void journal::append_raw(std::uint32_t len, std::uint32_t fletcher,
                         const std::string& payload) {
  std::string record;
  put_u32(record, len);
  put_u32(record, fletcher);
  record += payload;

  int fd = ::open(path_.c_str(), O_WRONLY | O_APPEND);
  if (fd < 0) {
    throw io_error("lablog: open for append failed", errno);
  }
  std::size_t written = 0;
  while (written < record.size()) {
    std::size_t remaining = record.size() - written;
    if (fail_after_bytes_ > 0 && written + remaining > fail_after_bytes_) {
      // Обрываем запись после fail_after_bytes_ байт.
      std::size_t can = (written < fail_after_bytes_)
                            ? (fail_after_bytes_ - written)
                            : 0;
      if (can > 0) {
        ssize_t n = ::write(fd, record.data() + written, can);
        (void)n;
      }
      ::close(fd);
      throw io_error("lablog: injected write failure", EIO);
    }
    ssize_t n = ::write(fd, record.data() + written, remaining);
    if (n < 0) {
      int e = errno;
      ::close(fd);
      throw io_error("lablog: write failed", e);
    }
    written += static_cast<std::size_t>(n);
  }
  // F = 0: fsync после каждой записи.
  if (::fsync(fd) != 0) {
    int e = errno;
    ::close(fd);
    throw io_error("lablog: fsync failed", e);
  }
  ::close(fd);
}

void journal::append(const operation& op) {
  std::string payload = encode_operation(op);
  std::uint32_t fletcher = fletcher32(payload);
  append_raw(static_cast<std::uint32_t>(payload.size()), fletcher, payload);
  ops_.push_back(op);
  valid_end_ += 8 + payload.size();
}

std::size_t journal::file_size() const {
  std::error_code ec;
  auto s = std::filesystem::file_size(path_, ec);
  if (ec) return 0;
  return s;
}

std::size_t journal::truncate_to_last_valid() {
  if (file_size() <= valid_end_) return valid_end_;
  std::error_code ec;
  std::filesystem::resize_file(path_, valid_end_, ec);
  if (ec) throw io_error("lablog: truncate failed", errno);
  return valid_end_;
}

}  // namespace lablog

// ---------- дополнительные методы (summary/compact) ----------

namespace lablog {

void journal::truncate_to_header() {
  std::error_code ec;
  std::filesystem::resize_file(path_, kHeaderSize, ec);
  if (ec) throw io_error("lablog: truncate to header failed", errno);
  ops_.clear();
  valid_end_ = kHeaderSize;
}

void journal::rewrite_with(const std::vector<operation>& ops) {
  // Пишем во временный файл: заголовок + записи.
  std::filesystem::path tmp = path_;
  tmp += ".tmp";
  std::string data;
  data.append(reinterpret_cast<const char*>(kMagic), 4);
  put_u32(data, kVersion);
  data.append(8, '\0');
  for (const auto& op : ops) {
    std::string payload = encode_operation(op);
    std::uint32_t fletcher = fletcher32(payload);
    put_u32(data, static_cast<std::uint32_t>(payload.size()));
    put_u32(data, fletcher);
    data += payload;
  }
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) throw io_error("lablog: cannot create temp journal", errno);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    if (!out) throw io_error("lablog: cannot write temp journal", errno);
  }
  // fsync временного файла (открываем через POSIX для fsync).
  int fd = ::open(tmp.c_str(), O_RDONLY);
  if (fd >= 0) {
    ::fsync(fd);
    ::close(fd);
  }
  // rename атомарно поверх journal.bin.
  if (std::rename(tmp.c_str(), path_.c_str()) != 0) {
    throw io_error("lablog: rename failed", errno);
  }
  ops_ = ops;
  valid_end_ = data.size();
}

void journal::check_header(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) throw io_error("lablog: cannot open file", errno);
  std::string header(16, '\0');
  in.read(header.data(), 16);
  if (in.gcount() < 16) {
    throw corrupt_error("lablog: header truncated", 0);
  }
  for (int i = 0; i < 4; ++i) {
    if (static_cast<unsigned char>(header[i]) != kMagic[i]) {
      throw corrupt_error("lablog: bad magic", 0);
    }
  }
  std::uint32_t ver = get_u32(reinterpret_cast<const unsigned char*>(header.data() + 4));
  if (ver != kVersion) {
    throw unknown_version("lablog: unknown version", 4);
  }
}

std::vector<operation> journal::read_operations(const std::filesystem::path& file) {
  check_header(file);
  std::ifstream in(file, std::ios::binary);
  if (!in) throw io_error("lablog: cannot open file", errno);
  std::string data((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  std::vector<operation> result;
  std::size_t pos = kHeaderSize;
  while (pos + 8 <= data.size()) {
    std::uint32_t len = get_u32(reinterpret_cast<const unsigned char*>(data.data() + pos));
    std::uint32_t stored = get_u32(reinterpret_cast<const unsigned char*>(data.data() + pos + 4));
    std::size_t payload_pos = pos + 8;
    if (payload_pos + len > data.size()) break;
    std::string payload = data.substr(payload_pos, len);
    if (fletcher32(payload) != stored) break;
    operation op;
    if (!decode_operation(payload, op)) break;
    result.push_back(std::move(op));
    pos = payload_pos + len;
  }
  return result;
}

}  // namespace lablog
