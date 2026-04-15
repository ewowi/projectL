#pragma once
// WsTestClient — minimal RFC 6455 WebSocket client for integration tests.
//
// Connects to a WS server, performs the HTTP/1.1 Upgrade handshake, then
// reads incoming frames using select()-based timeouts.
//
// Limitations (by design — this is a test helper, not a production client):
//   - Server→client frames only; never sends WS frames after the handshake.
//   - No fragmented frames; no ping/pong handling.
//   - readText() skips binary and control frames until a text frame arrives.
//   - Not thread-safe; use from one thread at a time.

#include <arpa/inet.h>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstdint>

class WsTestClient {
public:
    // Connect to host:port and perform the WebSocket handshake.
    // Returns true on success.  timeoutSec controls the handshake read timeout.
    bool connect(const char* host, uint16_t port, int timeoutSec = 5) {
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) return false;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port   = htons(port);
        if (inet_pton(AF_INET, host, &addr.sin_addr) <= 0) {
            ::close(fd_); fd_ = -1; return false;
        }
        if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            ::close(fd_); fd_ = -1; return false;
        }

        // HTTP Upgrade request (fixed key — we only verify the 101 response).
        const std::string req =
            std::string("GET / HTTP/1.1\r\n")
            + "Host: " + host + "\r\n"
            + "Upgrade: websocket\r\nConnection: Upgrade\r\n"
            + "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
            + "Sec-WebSocket-Version: 13\r\n\r\n";

        if (::send(fd_, req.data(), req.size(), 0) != (ssize_t)req.size()) {
            ::close(fd_); fd_ = -1; return false;
        }

        // Read response until blank line.
        std::string resp;
        char c;
        while (resp.size() < 8192) {
            if (!waitReadable(timeoutSec)) { ::close(fd_); fd_ = -1; return false; }
            if (::recv(fd_, &c, 1, 0) <= 0) { ::close(fd_); fd_ = -1; return false; }
            resp += c;
            if (resp.size() >= 4 && resp.compare(resp.size() - 4, 4, "\r\n\r\n") == 0)
                break;
        }
        return resp.find("101") != std::string::npos;
    }

    // Read the next text (opcode 0x01) frame, skipping binary and control frames.
    // Returns an empty string on timeout or error.
    std::string readText(int timeoutSec = 5) {
        auto deadline = std::chrono::steady_clock::now()
                      + std::chrono::seconds(timeoutSec);
        while (true) {
            int rem = static_cast<int>(
                std::chrono::duration_cast<std::chrono::seconds>(
                    deadline - std::chrono::steady_clock::now()).count());
            if (rem <= 0) return {};

            auto [opcode, payload] = readFrame(rem + 1);
            if (opcode < 0) return {};
            if (opcode == 0x01) return payload; // text frame — done
            // Binary, ping, pong, etc.: skip and try again.
        }
    }

    // Read the next binary (opcode 0x02) frame, skipping text and control frames.
    // Returns the raw payload bytes, or empty on timeout or error.
    //
    // Implementation note: remaining time is tracked in milliseconds and converted
    // to seconds with ceiling division before passing to readFrame/waitReadable.
    // Plain seconds truncation (floor) would drop to 0 after the very first frame
    // skip (~20 ms) and return empty before the binary frame arrives.
    std::vector<uint8_t> readBinary(int timeoutSec = 5) {
        auto deadline = std::chrono::steady_clock::now()
                      + std::chrono::seconds(timeoutSec);
        while (true) {
            int remMs = static_cast<int>(
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    deadline - std::chrono::steady_clock::now()).count());
            if (remMs <= 0) return {};
            // Ceiling: always pass ≥1 s to readFrame so sub-second remainders
            // still get a full waitReadable call.
            int remSec = (remMs + 999) / 1000;

            auto [opcode, payload] = readFrame(remSec);
            if (opcode < 0) return {};
            if (opcode == 0x02) {
                return std::vector<uint8_t>(
                    reinterpret_cast<const uint8_t*>(payload.data()),
                    reinterpret_cast<const uint8_t*>(payload.data()) + payload.size());
            }
            // Text, ping, pong, etc.: skip and try again.
        }
    }

    bool connected() const { return fd_ >= 0; }

    void close() {
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    }

    ~WsTestClient() { close(); }

private:
    int fd_ = -1;

    // Wait until fd_ is readable (or timeout).  Returns false on timeout/error.
    bool waitReadable(int timeoutSec) const {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd_, &fds);
        struct timeval tv{timeoutSec, 0};
        return ::select(fd_ + 1, &fds, nullptr, nullptr, &tv) > 0;
    }

    bool recvAll(uint8_t* buf, size_t n) {
        size_t got = 0;
        while (got < n) {
            if (!waitReadable(5)) return false;
            ssize_t r = ::recv(fd_, buf + got, n - got, 0);
            if (r <= 0) return false;
            got += static_cast<size_t>(r);
        }
        return true;
    }

    // Read one complete WebSocket frame.  Returns {opcode, payload}.
    // opcode == -1 signals a read error or timeout.
    std::pair<int, std::string> readFrame(int timeoutSec) {
        if (fd_ < 0 || !waitReadable(timeoutSec))
            return {-1, {}};

        uint8_t hdr[2];
        if (!recvAll(hdr, 2)) return {-1, {}};

        uint8_t  opcode     = hdr[0] & 0x0F;
        bool     masked     = (hdr[1] & 0x80) != 0;
        uint64_t payloadLen = hdr[1] & 0x7Fu;

        if (payloadLen == 126) {
            uint8_t ext[2];
            if (!recvAll(ext, 2)) return {-1, {}};
            payloadLen = (static_cast<uint64_t>(ext[0]) << 8) | ext[1];
        } else if (payloadLen == 127) {
            uint8_t ext[8];
            if (!recvAll(ext, 8)) return {-1, {}};
            payloadLen = 0;
            for (int i = 0; i < 8; ++i)
                payloadLen = (payloadLen << 8) | ext[i];
        }

        uint8_t mask[4] = {};
        if (masked) {
            if (!recvAll(mask, 4)) return {-1, {}};
        }

        // Guard against unreasonably large frames (e.g. corrupt stream).
        if (payloadLen > 256 * 1024) return {-1, {}};

        std::string payload;
        if (payloadLen > 0) {
            std::vector<uint8_t> tmp(payloadLen);
            if (!recvAll(tmp.data(), payloadLen)) return {-1, {}};
            payload.assign(reinterpret_cast<const char*>(tmp.data()), payloadLen);
        }

        if (masked)
            for (size_t i = 0; i < payload.size(); ++i)
                payload[i] ^= mask[i % 4];

        return {static_cast<int>(opcode), std::move(payload)};
    }
};
