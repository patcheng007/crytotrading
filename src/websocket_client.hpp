#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// Forward-declare OpenSSL types to keep this header dependency-free.
struct ssl_ctx_st;
struct ssl_st;
typedef struct ssl_ctx_st SSL_CTX;
typedef struct ssl_st     SSL;

// Minimal TLS WebSocket client using OpenSSL directly.
// Replaces Java's java.net.http.HttpClient WebSocket API.
//
// Env var  RAW_LOG=true  prints raw payloads to stderr.
class WebSocketClient {
public:
    using TextCallback = std::function<void(std::string_view)>;

    WebSocketClient(std::string host, int port, std::string path);
    ~WebSocketClient();

    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    void run(TextCallback on_text);

private:
    std::string host_;
    int         port_;
    std::string path_;
    int         sock_fd_{-1};
    SSL_CTX*    ctx_{nullptr};
    SSL*        ssl_{nullptr};

    // Internal read buffer – 64 KB; payloads larger than one buffer-fill are
    // handled by looping in consume().
    static constexpr size_t BUF_SIZE = 65536;
    std::array<uint8_t, BUF_SIZE> read_buf_{};
    size_t buf_start_{0};
    size_t buf_end_  {0};

    // Maximum single WebSocket payload we'll accept (64 MB guard).
    static constexpr uint64_t MAX_PAYLOAD = 64ULL * 1024 * 1024;

    void tcp_connect();
    void tls_connect();
    void ws_handshake();
    void recv_loop(const TextCallback& on_text);

    // Buffered TLS I/O
    void refill();
    void consume(uint8_t* out, size_t n);
    void ssl_write_all(const uint8_t* data, size_t n);

    // WebSocket helpers
    void send_pong(const std::string& payload);
    void send_ws_close();

    static std::string base64_encode(const uint8_t* data, size_t len);
    static std::string generate_ws_key();
};
