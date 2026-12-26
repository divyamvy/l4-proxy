#include "unique_fd.hpp"

#include <cerrno>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

namespace {

bool is_fd_open(int fd) {
  return ::fcntl(fd, F_GETFD) != -1 || errno != EBADF;
}

void move_assign(l4::UniqueFd& dst, l4::UniqueFd& src) {
  dst = std::move(src);
}

TEST(UniqueFdTest, ClosesDescriptorOnDestruction) {
  int fds[2]{-1, -1};
  ASSERT_EQ(::pipe(fds), 0);

  const int read_raw = fds[0];
  l4::UniqueFd write_end(fds[1]);
  {
    l4::UniqueFd read_end(read_raw);
    EXPECT_TRUE(read_end.valid());
    EXPECT_TRUE(is_fd_open(read_raw));
  }
  EXPECT_FALSE(is_fd_open(read_raw));
}

TEST(UniqueFdTest, MoveTransfersOwnership) {
  int fds[2]{-1, -1};
  ASSERT_EQ(::pipe(fds), 0);

  l4::UniqueFd write_end(fds[1]);
  l4::UniqueFd a(fds[0]);
  const int raw = a.get();

  l4::UniqueFd b(std::move(a));
  EXPECT_FALSE(a.valid());
  EXPECT_EQ(a.get(), -1);
  EXPECT_EQ(b.get(), raw);
  EXPECT_TRUE(is_fd_open(raw));

  move_assign(b, b);
  EXPECT_EQ(b.get(), raw);
  EXPECT_TRUE(is_fd_open(raw));
}

TEST(UniqueFdTest, ResetClosesPreviousFd) {
  int p1[2]{-1, -1};
  int p2[2]{-1, -1};
  ASSERT_EQ(::pipe(p1), 0);
  ASSERT_EQ(::pipe(p2), 0);

  l4::UniqueFd w1(p1[1]);
  l4::UniqueFd w2(p2[1]);
  l4::UniqueFd fd(p1[0]);

  fd.reset(p2[0]);
  EXPECT_FALSE(is_fd_open(p1[0]));
  EXPECT_TRUE(is_fd_open(p2[0]));
  EXPECT_EQ(fd.get(), p2[0]);
}

}  // namespace
