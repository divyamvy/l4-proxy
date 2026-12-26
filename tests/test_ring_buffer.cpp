#include "ring_buffer.hpp"
#include "unique_fd.hpp"

#include <array>
#include <cerrno>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace {

std::span<const uint8_t> as_bytes(std::string_view sv) {
  return {reinterpret_cast<const uint8_t*>(sv.data()), sv.size()};
}

TEST(RingBufferTest, WrapAroundPreservesByteOrder) {
  l4::RingBuffer rb(16);
  EXPECT_EQ(rb.write(as_bytes("0123456789ab")), size_t{12});
  EXPECT_EQ(rb.readable_bytes(), size_t{12});

  std::array<uint8_t, 8> out1{};
  EXPECT_EQ(rb.read(out1), size_t{8});
  EXPECT_EQ(std::string_view(reinterpret_cast<const char*>(out1.data()), 8), "01234567");

  EXPECT_EQ(rb.write(as_bytes("cdefghijkl")), size_t{10});
  EXPECT_EQ(rb.readable_bytes(), size_t{14});

  std::array<uint8_t, 14> out2{};
  EXPECT_EQ(rb.read(out2), size_t{14});
  EXPECT_EQ(std::string_view(reinterpret_cast<const char*>(out2.data()), 14), "89abcdefghijkl");
  EXPECT_TRUE(rb.empty());
}

TEST(RingBufferTest, ClampsWriteAtCapacity) {
  l4::RingBuffer rb(16);
  EXPECT_EQ(rb.write(as_bytes("0123456789abcdefghij")), size_t{16});
  EXPECT_TRUE(rb.full());
  EXPECT_EQ(rb.writable_bytes(), size_t{0});
}

TEST(RingBufferTest, ScatterGatherOverNonBlockingSocketPair) {
  int sv[2]{-1, -1};
  ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv), 0);
  l4::UniqueFd peer_a(sv[0]);
  l4::UniqueFd peer_b(sv[1]);

  l4::RingBuffer rb(16);

  // Advance head_ and tail_ to 10 so the next readv wraps across the end of buf_.
  ASSERT_EQ(rb.write(as_bytes("0123456789")), size_t{10});
  std::array<uint8_t, 10> discard{};
  ASSERT_EQ(rb.read(discard), size_t{10});

  const std::string payload = "ABCDEFGHIJKLMN";  // 14 bytes (6 at end + 8 wrapped)
  ASSERT_EQ(::write(peer_a.get(), payload.data(), payload.size()),
            static_cast<ssize_t>(payload.size()));

  const ssize_t nread = rb.read_from_fd(peer_b.get());
  ASSERT_EQ(nread, static_cast<ssize_t>(payload.size()));
  EXPECT_EQ(rb.readable_bytes(), payload.size());

  errno = 0;
  EXPECT_EQ(rb.read_from_fd(peer_b.get()), -1);
  EXPECT_TRUE(errno == EAGAIN || errno == EWOULDBLOCK);

  const ssize_t nwritten = rb.write_to_fd(peer_b.get());
  ASSERT_EQ(nwritten, static_cast<ssize_t>(payload.size()));
  EXPECT_TRUE(rb.empty());

  std::string received(payload.size(), '\0');
  ASSERT_EQ(::read(peer_a.get(), received.data(), received.size()),
            static_cast<ssize_t>(payload.size()));
  EXPECT_EQ(received, payload);
}

}  // namespace
