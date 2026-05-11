#pragma once
// WsServer — WebSocket server on port 81.
//
// On ESP32 (ARDUINO): a dedicated AsyncWebServer on port 81 with an AsyncWebSocket
//   handler at path "/". Shares the process with the HTTP server on port 80.
//
// On PC / rPi: a minimal RFC 6455 WebSocket server built on raw POSIX sockets.
//   SHA1 for the handshake is implemented inline (no external dependency).
//   Runs an accept loop in a background thread; each new client gets a short-lived
//   handshake thread and is then tracked in a shared client list.
//   Broadcasts iterate the list and remove any fd that fails a send (disconnect).
//
// Usage (both platforms):
//   WsServer ws;
//   ws.begin();
//   if (ws.hasClients()) {
//       ws.broadcastText(stateJson);           // text frame
//       ws.broadcastBinary(data, len);         // binary frame
//   }
//   ws.tick();   // ESP32: ws_.cleanupClients(); PC: no-op

#include <cstddef>
#include <cstdint>
#include <string>

static constexpr uint16_t kWsPort = 81;

// ---- ESP32 / Arduino ----------------------------------------------------------

#ifdef ARDUINO

  #include <AsyncWebSocket.h>
  #include <ESPAsyncWebServer.h>

class WsServer {
 public:
  WsServer() : wsServer_(kWsPort), ws_("/") {}

  void begin() {
    ws_.onEvent([](AsyncWebSocket* srv, AsyncWebSocketClient* client, AwsEventType type, void* /*arg*/, uint8_t* /*data*/, size_t /*len*/) {
      if (type == WS_EVT_CONNECT) {
        printf("[WsServer] client #%u connected\n", client->id());
      } else if (type == WS_EVT_DISCONNECT) {
        printf("[WsServer] client #%u disconnected\n", client->id());
        // tick() calls ws_.cleanupClients() each loop iteration to
        // reclaim closed slots.  No extra call needed here —
        // cleanupClients(N) evicts live clients beyond N, so passing
        // 0 would kill every currently-active connection.
        (void)srv;
      }
    });
    wsServer_.addHandler(&ws_);
    wsServer_.begin();
    // Pre-allocate ALL frame buffers here, before server.begin() and before
    // WiFi connects. The ESP32 WiFi STA connect sequence can corrupt the lwIP
    // heap free list; any large heap_caps_malloc call in driverTask after that
    // point may traverse deep enough into the corrupted list to return an IRAM
    // address, causing a LoadStoreError in serializeJson. Allocating here
    // guarantees clean heap at allocation time.
    //
    // Schema uses two buffers (A/B) that alternate on each push. This prevents
    // in-flight corruption: AsyncWebSocketMessage reads _WSbuffer->size() at
    // transmission time, so resizing a buffer while a previous push's message
    // still holds a reference to it corrupts that frame. By alternating, each
    // push writes to the buffer NOT currently held by any in-flight message.
    pixBuf_ = std::make_shared<std::vector<uint8_t>>(kMaxPixFrame, 0u);
    textBuf_ = std::make_shared<std::vector<uint8_t>>(kMaxTextFrame, 0u);
    schemaBufs_[0] = std::make_shared<std::vector<uint8_t>>(kMaxSchemaFrame, 0u);
    schemaBufs_[1] = std::make_shared<std::vector<uint8_t>>(kMaxSchemaFrame, 0u);
    printf("[WsServer] listening on ws://0.0.0.0:%u\n", (unsigned)kWsPort);
  }

  void broadcastText(const char* data, size_t len) {
    // AsyncWebSocket::text() calls makeSharedBuffer() which allocates a
    // shared_ptr<vector<uint8_t>> for the frame. An uncaught bad_alloc hits
    // std::terminate() → abort(). Guard against heap fragmentation by checking
    // the largest contiguous free block, not just total free heap.
    uint32_t need = (uint32_t)len + 8192u;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < need) {
      printf("[WsServer] skip broadcast: largest_block < need %u\n", need);
      return;
    }
    // Send only to clients whose queue is not full.  textAll() skips the
    // check and can stall the lwIP task when a slow/hidden browser tab
    // backs up; checking queueIsFull() per-client drops the frame instead.
    for (auto& c : ws_.getClients())
      if (c.status() == WS_CONNECTED && !c.queueIsFull()) c.text(data, len);
  }

  void broadcastText(const std::string& msg) { broadcastText(msg.c_str(), msg.size()); }

  void broadcastBinary(const uint8_t* data, size_t len) {
    if (pixBuf_ && len <= kMaxPixFrame) {
      // Re-use the pre-allocated shared buffer: memcpy then share the same
      // vector across all clients. The shared_ptr member keeps refcount >= 1
      // so the vector is never freed between frames.
      pixBuf_->resize(len);
      memcpy(pixBuf_->data(), data, len);
      for (auto& c : ws_.getClients())
        if (c.status() == WS_CONNECTED && !c.queueIsFull()) c.binary(pixBuf_);
      return;
    }
    // Fallback for oversized frames: guard before dynamic allocation.
    uint32_t need = (uint32_t)len + 8192u;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < need) {
      printf("[WsServer] skip binary broadcast: largest_block < need %u\n", need);
      return;
    }
    for (auto& c : ws_.getClients())
      if (c.status() == WS_CONNECTED && !c.queueIsFull()) c.binary(data, len);
  }

  char* textBufData() { return reinterpret_cast<char*>(textBuf_->data()); }
  size_t textBufSize() const { return kMaxTextFrame; }
  void broadcastTextBuf(size_t len) {
    if (!textBuf_ || len == 0 || len > kMaxTextFrame) return;
    textBuf_->resize(len);
    for (auto& c : ws_.getClients())
      if (c.status() == WS_CONNECTED && !c.queueIsFull()) c.text(textBuf_);
  }

  char* schemaBufData() { return reinterpret_cast<char*>(schemaBufs_[schemaIdx_]->data()); }
  size_t schemaBufSize() const { return kMaxSchemaFrame; }
  void broadcastSchemaBuf(size_t len) {
    auto& buf = schemaBufs_[schemaIdx_];
    if (!buf || len == 0 || len > kMaxSchemaFrame) return;
    buf->resize(len);
    for (auto& c : ws_.getClients())
      if (c.status() == WS_CONNECTED && !c.queueIsFull()) c.text(buf);
    schemaIdx_ ^= 1;  // alternate: next push writes to the other buffer
  }

  bool hasClients() const { return ws_.count() > 0; }

  // Format msg as a JSON log frame and broadcast to all connected clients.
  void broadcastLog(const char* msg) {
    if (!hasClients()) return;
    char frame[192];
    int n = snprintf(frame, sizeof(frame), "{\"t\":\"log\",\"m\":\"");
    for (const char* p = msg; *p && n < (int)sizeof(frame) - 4; ++p) {
      if (*p == '"' || *p == '\\') frame[n++] = '\\';
      frame[n++] = *p;
    }
    if (n < (int)sizeof(frame) - 2) {
      frame[n++] = '"';
      frame[n++] = '}';
      frame[n] = '\0';
    }
    broadcastText(std::string(frame));
  }

  // Call every loop() iteration to reclaim memory from closed connections.
  void tick() { ws_.cleanupClients(); }

 private:
  #ifndef PMM_MAX_PIX_FRAME
  static constexpr size_t kMaxPixFrame = 12320u;
  #else
  static constexpr size_t kMaxPixFrame = PMM_MAX_PIX_FRAME;
  #endif
  #ifndef PMM_MAX_TEXT_FRAME
  static constexpr size_t kMaxTextFrame = 8192u;
  #else
  static constexpr size_t kMaxTextFrame = PMM_MAX_TEXT_FRAME;
  #endif
  #ifndef PMM_MAX_SCHEMA_FRAME
  static constexpr size_t kMaxSchemaFrame = 16384u;
  #else
  static constexpr size_t kMaxSchemaFrame = PMM_MAX_SCHEMA_FRAME;
  #endif
  AsyncWebSocketSharedBuffer pixBuf_;
  AsyncWebSocketSharedBuffer textBuf_;
  AsyncWebSocketSharedBuffer schemaBufs_[2];
  uint8_t schemaIdx_ = 0;

  AsyncWebServer wsServer_;
  AsyncWebSocket ws_;
};

// ---- PC / rPi -----------------------------------------------------------------

#else

  #include "pal/PcSocketShims.h"
  #ifndef _WIN32
    #include <csignal>
  #endif

  #include <cstdio>
  #include <cstring>
  #include <mutex>
  #include <thread>
  #include <vector>

// ---- Inline SHA1 (FIPS 180-1, public domain) ---------------------------------
// Used only for computing the Sec-WebSocket-Accept handshake header.
struct _WsSha1 {
  uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
  uint64_t bits = 0;
  uint8_t buf[64] = {};
  uint32_t len = 0;

  static uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

  void compress(const uint8_t* b) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = ((uint32_t)b[i * 4] << 24) | ((uint32_t)b[i * 4 + 1] << 16) | ((uint32_t)b[i * 4 + 2] << 8) | (uint32_t)b[i * 4 + 3];
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], bv = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      uint32_t f, k;
      if (i < 20) {
        f = (bv & c) | ((~bv) & d);
        k = 0x5A827999u;
      } else if (i < 40) {
        f = bv ^ c ^ d;
        k = 0x6ED9EBA1u;
      } else if (i < 60) {
        f = (bv & c) | (bv & d) | (c & d);
        k = 0x8F1BBCDCu;
      } else {
        f = bv ^ c ^ d;
        k = 0xCA62C1D6u;
      }
      uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d;
      d = c;
      c = rol(bv, 30);
      bv = a;
      a = t;
    }
    h[0] += a;
    h[1] += bv;
    h[2] += c;
    h[3] += d;
    h[4] += e;
  }

  void update(const uint8_t* data, size_t n) {
    bits += (uint64_t)n * 8;
    while (n > 0) {
      size_t room = 64 - len;
      size_t take = n < room ? n : room;
      memcpy(buf + len, data, take);
      len += (uint32_t)take;
      data += take;
      n -= take;
      if (len == 64) {
        compress(buf);
        len = 0;
      }
    }
  }

  void final(uint8_t digest[20]) {
    buf[len++] = 0x80;
    if (len > 56) {
      while (len < 64) buf[len++] = 0;
      compress(buf);
      len = 0;
    }
    while (len < 56) buf[len++] = 0;
    for (int i = 7; i >= 0; --i) buf[56 + (7 - i)] = (bits >> (i * 8)) & 0xFF;
    compress(buf);
    for (int i = 0; i < 5; ++i) {
      digest[i * 4 + 0] = (h[i] >> 24) & 0xFF;
      digest[i * 4 + 1] = (h[i] >> 16) & 0xFF;
      digest[i * 4 + 2] = (h[i] >> 8) & 0xFF;
      digest[i * 4 + 3] = h[i] & 0xFF;
    }
  }
};

static std::string _wsBase64(const uint8_t* d, size_t n) {
  static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  o.reserve(((n + 2) / 3) * 4);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? (uint32_t)d[i + 2] : 0);
    o += t[(v >> 18) & 63];
    o += t[(v >> 12) & 63];
    o += (i + 1 < n) ? t[(v >> 6) & 63] : '=';
    o += (i + 2 < n) ? t[v & 63] : '=';
  }
  return o;
}

static std::string _wsAccept(const std::string& key) {
  std::string s = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  _WsSha1 sha;
  sha.update((const uint8_t*)s.data(), s.size());
  uint8_t d[20];
  sha.final(d);
  return _wsBase64(d, 20);
}

// Encode a server→client WebSocket frame (server never masks outgoing frames).
static std::vector<uint8_t> _wsFrame(int op, const uint8_t* data, size_t len) {
  std::vector<uint8_t> f;
  f.push_back(0x80 | (op & 0x0F));  // FIN + opcode
  if (len <= 125) {
    f.push_back((uint8_t)len);
  } else if (len <= 65535) {
    f.push_back(126);
    f.push_back((uint8_t)(len >> 8));
    f.push_back((uint8_t)(len));
  } else {
    f.push_back(127);
    for (int i = 7; i >= 0; --i) f.push_back((uint8_t)(len >> (i * 8)));
  }
  f.insert(f.end(), data, data + len);
  return f;
}
// ---- end SHA1/frame helpers ---------------------------------------------------

// ---- Platform socket shims (Windows / POSIX) ----------------------------------
// Socket shims (_wsOpen, _wsClose, _wsAcceptFd, _wsConnect, _wsRecv, _wsSend, _wsWait)
// are defined in pal/PcSocketShims.h (included above).
// ---- end platform socket shims ------------------------------------------------

  #ifndef MSG_NOSIGNAL
    #define MSG_NOSIGNAL 0  // macOS: SIGPIPE suppressed via signal() in begin()
  #endif

class WsServer {
 public:
  explicit WsServer(uint16_t port = kWsPort) : port_(port) {}

  void begin() {
  #ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
  #else
    ::signal(SIGPIPE, SIG_IGN);  // prevent crash on broken pipe (macOS + Linux)
  #endif

    listenFd_ = _wsOpen();
    if (listenFd_ < 0) {
      perror("[WsServer] socket");
      return;
    }

    int opt = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port_);

    if (bind(listenFd_, (sockaddr*)&addr, sizeof(addr)) < 0) {
      perror("[WsServer] bind");
      return;
    }
    listen(listenFd_, 10);

    acceptThread_ = std::thread([this] { acceptLoop(); });
    printf("[WsServer] listening on ws://0.0.0.0:%u\n", (unsigned)port_);
  }

  void broadcastText(const char* data, size_t len) { sendAll(_wsFrame(0x01, (const uint8_t*)data, len)); }

  void broadcastText(const std::string& msg) { broadcastText(msg.c_str(), msg.size()); }

  void broadcastBinary(const uint8_t* data, size_t len) { sendAll(_wsFrame(0x02, data, len)); }

  bool hasClients() const {
    std::lock_guard<std::mutex> lk(mx_);
    return !clients_.empty();
  }

  // Format msg as a JSON log frame and broadcast to all connected clients.
  void broadcastLog(const char* msg) {
    if (!hasClients()) return;
    char frame[192];
    int n = snprintf(frame, sizeof(frame), "{\"t\":\"log\",\"m\":\"");
    for (const char* p = msg; *p && n < (int)sizeof(frame) - 4; ++p) {
      if (*p == '"' || *p == '\\') frame[n++] = '\\';
      frame[n++] = *p;
    }
    if (n < (int)sizeof(frame) - 2) {
      frame[n++] = '"';
      frame[n++] = '}';
      frame[n] = '\0';
    }
    broadcastText(std::string(frame));
  }

  void tick() {}  // no-op on PC

  ~WsServer() {
    // Close the listen socket; this causes acceptLoop's ::accept() to return
    // with an error and the thread to exit so we can join it cleanly.
    if (listenFd_ >= 0) {
      _wsClose(listenFd_);
      listenFd_ = -1;
    }
    if (acceptThread_.joinable()) acceptThread_.join();
    // Close all open client fds so any in-flight handshake threads finish fast.
    std::lock_guard<std::mutex> lk(mx_);
    for (int fd : clients_) _wsClose(fd);
    clients_.clear();
  #ifdef _WIN32
    WSACleanup();
  #endif
  }

 private:
  uint16_t port_;
  int listenFd_ = -1;
  std::thread acceptThread_;
  mutable std::mutex mx_;
  std::vector<int> clients_;

  void acceptLoop() {
    while (true) {
      int fd = _wsAcceptFd(listenFd_);
      if (fd < 0) break;
      std::thread([this, fd] { handshake(fd); }).detach();
    }
  }

  void handshake(int fd) {
  #ifdef SO_NOSIGPIPE
    int ns = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, reinterpret_cast<const char*>(&ns), sizeof(ns));
  #endif
    // Read HTTP headers until blank line.
    std::string req;
    req.reserve(512);
    char c;
    while (req.size() < 8192) {
      if (_wsRecv(fd, &c, 1, 0) <= 0) {
        _wsClose(fd);
        return;
      }
      req += c;
      if (req.size() >= 4 && req.compare(req.size() - 4, 4, "\r\n\r\n") == 0) break;
    }
    // Extract Sec-WebSocket-Key.
    const std::string marker = "Sec-WebSocket-Key: ";
    auto p = req.find(marker);
    if (p == std::string::npos) {
      _wsClose(fd);
      return;
    }
    p += marker.size();
    auto e = req.find("\r\n", p);
    std::string key = req.substr(p, e - p);

    // Send 101 Switching Protocols.
    std::string resp =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " +
        _wsAccept(key) + "\r\n\r\n";
    if (_wsSend(fd, resp.data(), (int)resp.size(), MSG_NOSIGNAL) <= 0) {
      _wsClose(fd);
      return;
    }
    {
      std::lock_guard<std::mutex> lk(mx_);
      clients_.push_back(fd);
    }
    printf("[WsServer] client connected fd=%d\n", fd);
  }

  void sendAll(const std::vector<uint8_t>& frame) {
    std::lock_guard<std::mutex> lk(mx_);
    std::vector<int> alive;
    for (int fd : clients_) {
      if (_wsSend(fd, frame.data(), (int)frame.size(), MSG_NOSIGNAL) > 0)
        alive.push_back(fd);
      else {
        _wsClose(fd);
        printf("[WsServer] client disconnected\n");
      }
    }
    clients_ = std::move(alive);
  }
};

#endif  // ARDUINO
