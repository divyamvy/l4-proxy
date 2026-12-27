#include "unique_fd.hpp"

#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/socket.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

struct Backend {
  std::string ip;
  uint16_t port;
};

void set_tcp_nodelay(int fd) noexcept {
  int opt = 1;
  ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));
}

bool write_all(int fd, const uint8_t* data, size_t len) noexcept {
  size_t sent = 0;
  while (sent < len) {
    const ssize_t n = ::send(fd, data + sent, len - sent, MSG_NOSIGNAL);
    if (n < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    if (n == 0) return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

void relay(int src_fd, int dst_fd) noexcept {
  std::array<uint8_t, 16384> buf{};
  while (true) {
    const ssize_t n = ::read(src_fd, buf.data(), buf.size());
    if (n > 0) {
      if (!write_all(dst_fd, buf.data(), static_cast<size_t>(n))) {
        ::shutdown(src_fd, SHUT_RDWR);
        ::shutdown(dst_fd, SHUT_RDWR);
        return;
      }
    } else if (n == 0) {
      // Peer sent TCP FIN: close only the write half downstream so reverse replies finish.
      ::shutdown(dst_fd, SHUT_WR);
      return;
    } else {
      if (errno == EINTR) continue;
      ::shutdown(src_fd, SHUT_RDWR);
      ::shutdown(dst_fd, SHUT_RDWR);
      return;
    }
  }
}

l4::UniqueFd connect_backend(const Backend& b) noexcept {
  l4::UniqueFd fd(::socket(AF_INET, SOCK_STREAM, 0));
  if (!fd) return {};

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(b.port);
  if (::inet_pton(AF_INET, b.ip.c_str(), &addr.sin_addr) != 1) {
    return {};
  }
  if (::connect(fd.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) < 0) {
    return {};
  }
  set_tcp_nodelay(fd.get());
  return fd;
}

void handle_client(l4::UniqueFd client_fd, Backend target) noexcept {
  set_tcp_nodelay(client_fd.get());
  l4::UniqueFd backend_fd = connect_backend(target);
  if (!backend_fd) {
    return;
  }

  const int cfd = client_fd.get();
  const int bfd = backend_fd.get();

  try {
    std::thread b2c(relay, bfd, cfd);
    relay(cfd, bfd);
    b2c.join();
  } catch (const std::exception&) {
    // Out of thread quota under extreme concurrency; UniqueFd closes both sockets on exit.
  }
}

l4::UniqueFd create_listen_socket(uint16_t port) {
  l4::UniqueFd fd(::socket(AF_INET, SOCK_STREAM, 0));
  if (!fd) {
    throw std::system_error(errno, std::generic_category(), "socket");
  }

  int opt = 1;
  if (::setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
    throw std::system_error(errno, std::generic_category(), "setsockopt(SO_REUSEADDR)");
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = INADDR_ANY;
  addr.sin_port = htons(port);

  if (::bind(fd.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) < 0) {
    throw std::system_error(errno, std::generic_category(), "bind");
  }
  if (::listen(fd.get(), SOMAXCONN) < 0) {
    throw std::system_error(errno, std::generic_category(), "listen");
  }
  return fd;
}

}  // namespace

int main() {
  ::signal(SIGPIPE, SIG_IGN);

  const uint16_t listen_port = 8080;
  const std::vector<Backend> backends = {
      {"127.0.0.1", 9001},
      {"127.0.0.1", 9002},
  };

  l4::UniqueFd listen_fd = create_listen_socket(listen_port);
  std::cout << "v0.1 blocking proxy listening on 0.0.0.0:" << listen_port << '\n';

  size_t rr_index = 0;
  while (true) {
    const int raw_client = ::accept(listen_fd.get(), nullptr, nullptr);
    if (raw_client < 0) {
      if (errno == EINTR) continue;
      std::cerr << "accept failed: " << std::strerror(errno) << '\n';
      continue;
    }

    l4::UniqueFd client_fd(raw_client);
    const Backend target = backends[rr_index++ % backends.size()];

    try {
      std::thread(handle_client, std::move(client_fd), target).detach();
    } catch (const std::system_error& e) {
      std::cerr << "thread spawn failed: " << e.what() << '\n';
    }
  }
}
