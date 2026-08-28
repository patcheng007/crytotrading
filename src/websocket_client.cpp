#include "websocket_client.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include <openssl/bio.h>
#include <openssl/buffer.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

// ── Helpers ──────────────────────────────────────────────────────────────────

static std::string ssl_error_string() {
    char buf[256];
    unsigned long e = ERR_get_error();
    ERR_error_string_n(e, buf, sizeof(buf));
    return {buf};
}

// ── Constructor / Destructor ─────────────────────────────────────────────────

WebSocketClient::WebSocketClient(std::string host, int port, std::string path)
    : host_(std::move(host)), port_(port), path_(std::move(path)) {}

WebSocketClient::~WebSocketClient() {
    if (ssl_)     { SSL_free(ssl_);         ssl_  = nullptr; }
    if (ctx_)     { SSL_CTX_free(ctx_);     ctx_  = nullptr; }
    if (sock_fd_ >= 0) { close(sock_fd_);   sock_fd_ = -1;   }
}

// ── Public ───────────────────────────────────────────────────────────────────

void WebSocketClient::run(TextCallback on_text) {
    tcp_connect();
    tls_connect();
    ws_handshake();
    recv_loop(on_text);
}

// ── TCP ──────────────────────────────────────────────────────────────────────

void WebSocketClient::tcp_connect() {
    struct addrinfo hints{};
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* result = nullptr;
    int ret = getaddrinfo(host_.c_str(), std::to_string(port_).c_str(), &hints, &result);
    if (ret != 0)
        throw std::runtime_error(std::string("getaddrinfo: ") + gai_strerror(ret));

    for (auto* rp = result; rp != nullptr; rp = rp->ai_next) {
        sock_fd_ = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock_fd_ == -1) continue;
        if (::connect(sock_fd_, rp->ai_addr, rp->ai_addrlen) == 0) break;
        ::close(sock_fd_);
        sock_fd_ = -1;
    }
    freeaddrinfo(result);

    if (sock_fd_ == -1)
        throw std::runtime_error("Cannot connect to " + host_ + ":" + std::to_string(port_));
}

// ── TLS ──────────────────────────────────────────────────────────────────────

void WebSocketClient::tls_connect() {
    OPENSSL_init_ssl(0, nullptr);
    OPENSSL_init_crypto(0, nullptr);

    ctx_ = SSL_CTX_new(TLS_client_method());
    if (!ctx_) throw std::runtime_error("SSL_CTX_new: " + ssl_error_string());

    // Load CA bundle: prefer Homebrew path, fall back to OpenSSL defaults.
    const char* caFile = "/opt/homebrew/etc/openssl@3/cert.pem";
    if (SSL_CTX_load_verify_locations(ctx_, caFile, nullptr) != 1)
        SSL_CTX_set_default_verify_paths(ctx_);

    SSL_CTX_set_verify(ctx_, SSL_VERIFY_PEER, nullptr);

    ssl_ = SSL_new(ctx_);
    if (!ssl_) throw std::runtime_error("SSL_new: " + ssl_error_string());

    SSL_set_fd(ssl_, sock_fd_);
    SSL_set_tlsext_host_name(ssl_, host_.c_str());  // SNI

    // Strict hostname verification (OpenSSL 1.1.0+)
    SSL_set_hostflags(ssl_, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    SSL_set1_host(ssl_, host_.c_str());

    if (SSL_connect(ssl_) != 1)
        throw std::runtime_error("SSL_connect: " + ssl_error_string());
}

// ── WebSocket handshake ───────────────────────────────────────────────────────

void WebSocketClient::ws_handshake() {
    std::string key = generate_ws_key();
    std::string req =
        "GET " + path_ + " HTTP/1.1\r\n"
        "Host: " + host_ + "\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: " + key + "\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "\r\n";

    ssl_write_all(reinterpret_cast<const uint8_t*>(req.data()), req.size());

    // Read HTTP response headers until CRLFCRLF
    std::string resp;
    resp.reserve(1024);
    for (;;) {
        uint8_t c;
        consume(&c, 1);
        resp += static_cast<char>(c);
        size_t n = resp.size();
        if (n >= 4 && resp[n-4] == '\r' && resp[n-3] == '\n' &&
                      resp[n-2] == '\r' && resp[n-1] == '\n') break;
    }
    if (resp.find("101") == std::string::npos)
        throw std::runtime_error("WebSocket upgrade failed:\n" + resp);
}

// ── Frame receive loop ───────────────────────────────────────────────────────

void WebSocketClient::recv_loop(const TextCallback& on_text) {
    std::string fragment;  // accumulates multi-frame messages

    for (;;) {
        uint8_t hdr[2];
        consume(hdr, 2);

        bool    fin        = (hdr[0] & 0x80) != 0;
        uint8_t opcode     = hdr[0] & 0x0F;
        bool    masked     = (hdr[1] & 0x80) != 0;
        uint64_t plen      =  hdr[1] & 0x7F;

        if (plen == 126) {
            uint8_t ext[2]; consume(ext, 2);
            plen = (static_cast<uint64_t>(ext[0]) << 8) | ext[1];
        } else if (plen == 127) {
            uint8_t ext[8]; consume(ext, 8);
            plen = 0;
            for (int i = 0; i < 8; i++) plen = (plen << 8) | ext[i];
        }

        if (plen > MAX_PAYLOAD)
            throw std::runtime_error("WebSocket payload too large: " + std::to_string(plen));

        uint8_t mask[4] = {};
        if (masked) consume(mask, 4);

        std::string payload(plen, '\0');
        consume(reinterpret_cast<uint8_t*>(payload.data()), plen);

        if (masked)
            for (size_t i = 0; i < plen; i++) payload[i] ^= mask[i & 3];

        switch (opcode) {
            case 0x0:  // continuation frame
                fragment += payload;
                if (fin) { on_text(fragment); fragment.clear(); }
                break;
            case 0x1:  // text frame
                if (fin) { on_text(payload); }
                else     { fragment = std::move(payload); }
                break;
            case 0x2:  // binary – ignore
                break;
            case 0x8:  // connection close
                send_ws_close();
                return;
            case 0x9:  // ping → reply pong
                send_pong(payload);
                break;
            case 0xA:  // pong – ignore
                break;
            default:
                break;
        }
    }
}

// ── Buffered TLS I/O ─────────────────────────────────────────────────────────

void WebSocketClient::refill() {
    // Compact: slide unconsumed bytes to the front of the buffer.
    size_t rem = buf_end_ - buf_start_;
    if (rem > 0 && buf_start_ > 0)
        memmove(read_buf_.data(), read_buf_.data() + buf_start_, rem);
    buf_start_ = 0;
    buf_end_   = rem;

    size_t space = BUF_SIZE - buf_end_;
    if (space == 0)
        throw std::runtime_error("Internal read buffer overflow");

    int n = SSL_read(ssl_, read_buf_.data() + buf_end_, static_cast<int>(space));
    if (n <= 0) {
        int err = SSL_get_error(ssl_, n);
        if (err == SSL_ERROR_ZERO_RETURN)
            throw std::runtime_error("TLS connection closed by peer");
        throw std::runtime_error("SSL_read error " + std::to_string(err));
    }
    buf_end_ += static_cast<size_t>(n);
}

void WebSocketClient::consume(uint8_t* out, size_t n) {
    size_t got = 0;
    while (got < n) {
        if (buf_start_ >= buf_end_) refill();
        size_t avail = buf_end_ - buf_start_;
        size_t take  = std::min(avail, n - got);
        if (out) memcpy(out + got, read_buf_.data() + buf_start_, take);
        buf_start_ += take;
        got        += take;
    }
}

void WebSocketClient::ssl_write_all(const uint8_t* data, size_t n) {
    size_t sent = 0;
    while (sent < n) {
        int w = SSL_write(ssl_, data + sent, static_cast<int>(n - sent));
        if (w <= 0) {
            int err = SSL_get_error(ssl_, w);
            throw std::runtime_error("SSL_write error " + std::to_string(err));
        }
        sent += static_cast<size_t>(w);
    }
}

// ── WebSocket send helpers ────────────────────────────────────────────────────

// Build a masked client frame and write it.
static void write_masked_frame(uint8_t opcode, const uint8_t* payload, size_t plen,
                               std::function<void(const uint8_t*, size_t)> write_fn) {
    uint8_t mask[4];
    RAND_bytes(mask, 4);

    std::vector<uint8_t> frame;
    frame.reserve(2 + 8 + 4 + plen);
    frame.push_back(0x80 | opcode);  // FIN + opcode

    if (plen <= 125) {
        frame.push_back(0x80 | static_cast<uint8_t>(plen));
    } else if (plen <= 65535) {
        frame.push_back(0x80 | 126);
        frame.push_back(static_cast<uint8_t>((plen >> 8) & 0xFF));
        frame.push_back(static_cast<uint8_t>( plen       & 0xFF));
    } else {
        frame.push_back(0x80 | 127);
        for (int i = 7; i >= 0; i--)
            frame.push_back(static_cast<uint8_t>((plen >> (i * 8)) & 0xFF));
    }
    for (int i = 0; i < 4; i++) frame.push_back(mask[i]);
    for (size_t i = 0; i < plen; i++)
        frame.push_back(static_cast<uint8_t>(payload[i]) ^ mask[i & 3]);

    write_fn(frame.data(), frame.size());
}

void WebSocketClient::send_pong(const std::string& payload) {
    write_masked_frame(0x0A,
        reinterpret_cast<const uint8_t*>(payload.data()), payload.size(),
        [this](const uint8_t* d, size_t n){ ssl_write_all(d, n); });
}

void WebSocketClient::send_ws_close() {
    write_masked_frame(0x08, nullptr, 0,
        [this](const uint8_t* d, size_t n){ ssl_write_all(d, n); });
}

// ── Utilities ────────────────────────────────────────────────────────────────

std::string WebSocketClient::base64_encode(const uint8_t* data, size_t len) {
    BIO* b64 = BIO_new(BIO_f_base64());
    BIO* mem = BIO_new(BIO_s_mem());
    BIO_set_flags(b64, BIO_FLAGS_BASE64_NO_NL);
    BIO_push(b64, mem);
    BIO_write(b64, data, static_cast<int>(len));
    BIO_flush(b64);
    BUF_MEM* bptr;
    BIO_get_mem_ptr(b64, &bptr);
    std::string result(bptr->data, bptr->length);
    BIO_free_all(b64);
    return result;
}

std::string WebSocketClient::generate_ws_key() {
    uint8_t bytes[16];
    RAND_bytes(bytes, 16);
    return base64_encode(bytes, 16);
}
