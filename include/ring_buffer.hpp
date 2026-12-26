#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <sys/types.h>
#include <vector>

namespace l4 {

class RingBuffer {
 public:
  explicit RingBuffer(size_t capacity = 65536);

  [[nodiscard]] size_t capacity() const noexcept { return buf_.size(); }
  [[nodiscard]] size_t readable_bytes() const noexcept { return size_; }
  [[nodiscard]] size_t writable_bytes() const noexcept { return buf_.size() - size_; }
  [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
  [[nodiscard]] bool full() const noexcept { return size_ == buf_.size(); }

  size_t write(std::span<const uint8_t> data) noexcept;
  size_t read(std::span<uint8_t> out) noexcept;

  // Returns >0 bytes read, 0 on peer EOF, or -1 on error (errno preserved).
  // Returns -1 with errno=ENOBUFS if called while full() to avoid EOF ambiguity.
  ssize_t read_from_fd(int fd) noexcept;

  // Returns >=0 bytes written, or -1 on error (errno preserved).
  ssize_t write_to_fd(int fd) noexcept;

 private:
  std::vector<uint8_t> buf_;
  size_t head_ = 0;
  size_t tail_ = 0;
  size_t size_ = 0;
};

}  // namespace l4
