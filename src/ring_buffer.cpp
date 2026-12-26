#include "ring_buffer.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <sys/uio.h>

namespace l4 {

RingBuffer::RingBuffer(size_t capacity) : buf_(capacity) {
  if (capacity == 0) {
    throw std::invalid_argument("RingBuffer capacity must be > 0");
  }
}

size_t RingBuffer::write(std::span<const uint8_t> data) noexcept {
  const size_t to_write = std::min(data.size(), writable_bytes());
  if (to_write == 0) {
    return 0;
  }

  const size_t first = std::min(to_write, buf_.size() - tail_);
  std::memcpy(buf_.data() + tail_, data.data(), first);

  const size_t second = to_write - first;
  if (second > 0) {
    std::memcpy(buf_.data(), data.data() + first, second);
  }

  tail_ = (tail_ + to_write) % buf_.size();
  size_ += to_write;
  return to_write;
}

size_t RingBuffer::read(std::span<uint8_t> out) noexcept {
  const size_t to_read = std::min(out.size(), readable_bytes());
  if (to_read == 0) {
    return 0;
  }

  const size_t first = std::min(to_read, buf_.size() - head_);
  std::memcpy(out.data(), buf_.data() + head_, first);

  const size_t second = to_read - first;
  if (second > 0) {
    std::memcpy(out.data() + first, buf_.data(), second);
  }

  head_ = (head_ + to_read) % buf_.size();
  size_ -= to_read;
  return to_read;
}

ssize_t RingBuffer::read_from_fd(int fd) noexcept {
  if (full()) {
    errno = ENOBUFS;
    return -1;
  }

  const size_t space = writable_bytes();
  const size_t first = std::min(space, buf_.size() - tail_);
  const size_t second = space - first;

  struct iovec iov[2];
  int iovcnt = 1;
  iov[0].iov_base = buf_.data() + tail_;
  iov[0].iov_len = first;

  if (second > 0) {
    iov[1].iov_base = buf_.data();
    iov[1].iov_len = second;
    iovcnt = 2;
  }

  const ssize_t n = ::readv(fd, iov, iovcnt);
  if (n > 0) {
    const auto bytes = static_cast<size_t>(n);
    tail_ = (tail_ + bytes) % buf_.size();
    size_ += bytes;
  }
  return n;
}

ssize_t RingBuffer::write_to_fd(int fd) noexcept {
  if (empty()) {
    return 0;
  }

  const size_t avail = readable_bytes();
  const size_t first = std::min(avail, buf_.size() - head_);
  const size_t second = avail - first;

  struct iovec iov[2];
  int iovcnt = 1;
  iov[0].iov_base = buf_.data() + head_;
  iov[0].iov_len = first;

  if (second > 0) {
    iov[1].iov_base = buf_.data();
    iov[1].iov_len = second;
    iovcnt = 2;
  }

  const ssize_t n = ::writev(fd, iov, iovcnt);
  if (n > 0) {
    const auto bytes = static_cast<size_t>(n);
    head_ = (head_ + bytes) % buf_.size();
    size_ -= bytes;
  }
  return n;
}

}  // namespace l4
