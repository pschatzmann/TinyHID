#pragma once
/**
 * @file PosixStreams.h
 * @brief Arduino Streams on Linux file descriptors: serial ports, TCP client/server, stdin/stdout.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include "../core/Logger.h"
#include "../core/Platform.h"

namespace thid {

/**
 * @brief Non-blocking Stream on a read and a write file descriptor.
 * write() blocks (with poll) until all bytes are written or the descriptor fails.
 */
class FdStream : public Stream {
 public:
  /// Creates a stream without file descriptors.
  FdStream() = default;
  /// Uses the file descriptors `readFd` and `writeFd` (-1: none).
  FdStream(int readFd, int writeFd) { setFds(readFd, writeFd); }

  /// Replaces the file descriptors (-1: none).
  void setFds(int readFd, int writeFd) {
    rfd_ = readFd;
    wfd_ = writeFd;
    if (rfd_ >= 0) fcntl(rfd_, F_SETFL, fcntl(rfd_, F_GETFL) | O_NONBLOCK);
    len_ = pos_ = 0;
  }

  /// Number of bytes that can be read without blocking.
  int available() override {
    fill();
    return (int)(len_ - pos_);
  }
  /// Reads one byte; returns -1 if none is available.
  int read() override {
    fill();
    return pos_ < len_ ? buf_[pos_++] : -1;
  }
  /// Returns the next byte without removing it, or -1.
  int peek() override {
    fill();
    return pos_ < len_ ? buf_[pos_] : -1;
  }
  /// Writes one byte.
  size_t write(uint8_t b) override { return write(&b, 1); }
  /// Writes `len` bytes; returns the number written.
  size_t write(const uint8_t* data, size_t len) override {
    if (wfd_ < 0) return 0;
    size_t done = 0;
    while (done < len) {
      ssize_t n = ::write(wfd_, data + done, len - done);
      if (n > 0) {
        done += (size_t)n;
        continue;
      }
      if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
        pollfd p{wfd_, POLLOUT, 0};
        if (::poll(&p, 1, 200) <= 0) break;
        continue;
      }
      onError();
      break;
    }
    return done;
  }
  using Print::write;
  /// Number of bytes that can be written.
  int availableForWrite() override { return wfd_ >= 0 ? 4096 : 0; }

  /// True while the descriptors are usable.
  virtual bool isOpen() const { return rfd_ >= 0 || wfd_ >= 0; }

 protected:
  int rfd_ = -1, wfd_ = -1;
  uint8_t buf_[512];
  size_t len_ = 0, pos_ = 0;

  /// Called on read EOF or a write error.
  virtual void onError() {}

  /// Reads more data into the buffer when it is empty.
  void fill() {
    if (pos_ < len_ || rfd_ < 0) return;
    ssize_t n = ::read(rfd_, buf_, sizeof(buf_));
    if (n > 0) {
      len_ = (size_t)n;
      pos_ = 0;
    } else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
      onError();
    }
  }
};

/// stdin/stdout as Stream (e.g. to pipe frames through ssh or socat).
class StdioStream : public FdStream {
 public:
  /// Reads from stdin and writes to stdout.
  StdioStream() : FdStream(0, 1) {}
};

/**
 * @brief Serial port (/dev/ttyUSB0, /dev/ttyACM0 ...) in raw mode, 8N1.
 */
class PosixSerialStream : public FdStream {
 public:
  /// Serial port at `path` with `baud`; call begin() to open it.
  explicit PosixSerialStream(const char* path, uint32_t baud = 115200) : baud_(baud) {
    strncpy(path_, path, sizeof(path_) - 1);
  }
  ~PosixSerialStream() override { close(); }

  /// Opens and configures the serial port.
  bool begin() {
    int fd = ::open(path_, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
      THID_LOGGER.error("%s: %s", path_, strerror(errno));
      return false;
    }
    termios t{};
    tcgetattr(fd, &t);
    cfmakeraw(&t);
    speed_t s = speed(baud_);
    cfsetispeed(&t, s);
    cfsetospeed(&t, s);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_cflag &= ~CRTSCTS;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &t) != 0) THID_LOGGER.warning("%s: tcsetattr: %s", path_, strerror(errno));
    tcflush(fd, TCIOFLUSH);
    setFds(fd, fd);
    THID_LOGGER.info("%s: open at %lu baud", path_, (unsigned long)baud_);
    return true;
  }
  /// Closes the serial port.
  void close() {
    if (rfd_ >= 0) ::close(rfd_);
    rfd_ = wfd_ = -1;
  }
  /// Waits until all data is sent.
  void flush() override {
    if (wfd_ >= 0) tcdrain(wfd_);
  }

 private:
  char path_[256] = {0};
  uint32_t baud_;

  static speed_t speed(uint32_t baud) {
    switch (baud) {
      case 9600: return B9600;
      case 19200: return B19200;
      case 38400: return B38400;
      case 57600: return B57600;
      case 115200: return B115200;
      case 230400: return B230400;
      case 460800: return B460800;
      case 921600: return B921600;
      case 1000000: return B1000000;
      case 2000000: return B2000000;
      default:
        THID_LOGGER.warning("unsupported baud rate %lu, using 115200", (unsigned long)baud);
        return B115200;
    }
  }
};

/**
 * @brief TCP client that connects (and reconnects) to host:port.
 * Call poll() regularly (TcpClientInput/Output wrappers are not needed: the
 * StreamInput/StreamOutput just see no data while disconnected).
 */
class TcpClientStream : public FdStream {
 public:
  /// TCP client for `host`:`port`; connects and reconnects by itself.
  TcpClientStream(const char* host, uint16_t port) : port_(port) { strncpy(host_, host, sizeof(host_) - 1); }
  ~TcpClientStream() override { disconnect(); }

  /// Connects if not connected (at most once per second); returns true when connected.
  bool poll() {
    if (fd_ >= 0) return true;
    if (lastTry_ && millis() - lastTry_ < 1000) return false;
    lastTry_ = millis();
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    char port[8];
    snprintf(port, sizeof(port), "%u", port_);
    if (getaddrinfo(host_, port, &hints, &res) != 0) return false;
    for (addrinfo* a = res; a; a = a->ai_next) {
      int fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if (fd < 0) continue;
      if (::connect(fd, a->ai_addr, a->ai_addrlen) == 0) {
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        fd_ = fd;
        break;
      }
      ::close(fd);
    }
    freeaddrinfo(res);
    if (fd_ < 0) return false;
    setFds(fd_, fd_);
    THID_LOGGER.info("tcp: connected to %s:%u", host_, port_);
    if (onConnect_) onConnect_(ref_);
    return true;
  }

  /// Called after each (re)connect, e.g. to send a hello frame.
  void onConnect(void (*cb)(void*), void* ref) {
    onConnect_ = cb;
    ref_ = ref;
  }
  /// True while connected.
  bool isOpen() const override { return fd_ >= 0; }

  /// Number of bytes that can be read (connects if needed).
  int available() override {
    poll();
    return FdStream::available();
  }
  /// Writes `n` bytes (connects if needed).
  size_t write(const uint8_t* d, size_t n) override {
    if (!poll()) return 0;
    return FdStream::write(d, n);
  }
  using FdStream::write;

  /// Closes the connection.
  void disconnect() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    setFds(-1, -1);
  }

 protected:
  void onError() override {
    if (fd_ >= 0) THID_LOGGER.warning("tcp: connection to %s:%u lost", host_, port_);
    disconnect();
  }

 private:
  char host_[128] = {0};
  uint16_t port_;
  int fd_ = -1;
  uint32_t lastTry_ = 0;
  void (*onConnect_)(void*) = nullptr;
  void* ref_ = nullptr;
};

/**
 * @brief TCP server for one client at a time: accepts connections on `port`;
 * a new client replaces the old one.
 */
class TcpServerStream : public FdStream {
 public:
  /// TCP server on `port`; call begin() to listen.
  explicit TcpServerStream(uint16_t port) : port_(port) {}
  ~TcpServerStream() override {
    dropClient();
    if (listenFd_ >= 0) ::close(listenFd_);
  }

  /// Starts listening.
  bool begin() {
    listenFd_ = ::socket(AF_INET6, SOCK_STREAM, 0);
    bool v6 = listenFd_ >= 0;
    if (!v6) listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) return false;
    int one = 1, zero = 0;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    int rc;
    if (v6) {
      setsockopt(listenFd_, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof(zero));
      sockaddr_in6 a{};
      a.sin6_family = AF_INET6;
      a.sin6_addr = in6addr_any;
      a.sin6_port = htons(port_);
      rc = ::bind(listenFd_, (sockaddr*)&a, sizeof(a));
    } else {
      sockaddr_in a{};
      a.sin_family = AF_INET;
      a.sin_addr.s_addr = INADDR_ANY;
      a.sin_port = htons(port_);
      rc = ::bind(listenFd_, (sockaddr*)&a, sizeof(a));
    }
    if (rc != 0 || ::listen(listenFd_, 2) != 0) {
      THID_LOGGER.error("tcp: listen on port %u: %s", port_, strerror(errno));
      ::close(listenFd_);
      listenFd_ = -1;
      return false;
    }
    fcntl(listenFd_, F_SETFL, fcntl(listenFd_, F_GETFL) | O_NONBLOCK);
    THID_LOGGER.info("tcp: listening on port %u", port_);
    return true;
  }

  /// Accepts a waiting client; returns true while a client is connected.
  bool poll() {
    if (listenFd_ < 0) return false;
    int c = ::accept(listenFd_, nullptr, nullptr);
    if (c >= 0) {
      dropClient();
      int one = 1;
      setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
      clientFd_ = c;
      setFds(c, c);
      THID_LOGGER.info("tcp: client connected on port %u", port_);
      if (onConnect_) onConnect_(ref_);
    }
    return clientFd_ >= 0;
  }

  /// Calls `cb(ref)` when a client connects.
  void onConnect(void (*cb)(void*), void* ref) {
    onConnect_ = cb;
    ref_ = ref;
  }
  /// True while a client is connected.
  bool isOpen() const override { return clientFd_ >= 0; }

  /// Number of bytes that can be read (accepts a client if needed).
  int available() override {
    poll();
    return FdStream::available();
  }
  /// Writes `n` bytes to the connected client.
  size_t write(const uint8_t* d, size_t n) override {
    if (!poll()) return 0;
    return FdStream::write(d, n);
  }
  using FdStream::write;

 protected:
  void onError() override {
    if (clientFd_ >= 0) THID_LOGGER.info("tcp: client disconnected");
    dropClient();
  }

 private:
  uint16_t port_;
  int listenFd_ = -1;
  int clientFd_ = -1;
  void (*onConnect_)(void*) = nullptr;
  void* ref_ = nullptr;

  void dropClient() {
    if (clientFd_ >= 0) ::close(clientFd_);
    clientFd_ = -1;
    setFds(-1, -1);
  }
};

}  // namespace thid
