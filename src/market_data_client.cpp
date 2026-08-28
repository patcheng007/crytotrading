#include "market_data_client.hpp"
#include "fixed_point.hpp"
#include "websocket_client.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

MarketDataClient::MarketDataClient(std::string host, int port, std::string path,
                                   OrderBook& orderBook)
    : host_(std::move(host)), port_(port), path_(std::move(path)),
      orderBook_(orderBook),
      rawLogEnabled_      (isRawLogEnabled()),
      printCounterEnabled_(isPrintCounterEnabled()) {}

void MarketDataClient::connectAndRun() {
    WebSocketClient ws(host_, port_, path_);
    ws.run([this](std::string_view payload) {
        handlePayload(payload);
    });
}

void MarketDataClient::handlePayload(std::string_view payload) {
    int len   = static_cast<int>(payload.size());
    int start = firstNonWhitespace(payload, len);
    if (start < 0 || payload[start] != '{') return;

    if (rawLogEnabled_) {
        std::cerr << "RAW: " << payload << '\n';
    }

    parser_.applyUpdate(payload, start, len, orderBook_);

    if (printCounterEnabled_) {
        updateCount_++;
        if ((updateCount_ % 1000) == 0)
            std::cerr << "updates=" << updateCount_ << '\n';
    }

    if (orderBook_.bestQuote(bestQuote_)) {
        if (shouldPrint(bestQuote_))
            writeQuote(bestQuote_);
    }
}

bool MarketDataClient::shouldPrint(const OrderBook::BestQuote& q) {
    if (!hasLast_) {
        lastBidPrice_ = q.bidPrice; lastBidQty_ = q.bidQty;
        lastAskPrice_ = q.askPrice; lastAskQty_ = q.askQty;
        hasLast_ = true;
        return true;
    }
    if (q.bidPrice != lastBidPrice_ || q.bidQty   != lastBidQty_  ||
        q.askPrice != lastAskPrice_ || q.askQty   != lastAskQty_) {
        lastBidPrice_ = q.bidPrice; lastBidQty_ = q.bidQty;
        lastAskPrice_ = q.askPrice; lastAskQty_ = q.askQty;
        return true;
    }
    return false;
}

void MarketDataClient::writeQuote(const OrderBook::BestQuote& q) {
    int idx = 0;
    idx = FixedPoint::formatPrice(outputBuffer_, idx, q.bidPrice);
    idx = appendSeparator(outputBuffer_, idx);
    idx = FixedPoint::formatQty  (outputBuffer_, idx, q.bidQty);
    idx = appendSeparator(outputBuffer_, idx);
    idx = FixedPoint::formatPrice(outputBuffer_, idx, q.askPrice);
    idx = appendSeparator(outputBuffer_, idx);
    idx = FixedPoint::formatQty  (outputBuffer_, idx, q.askQty);
    outputBuffer_[idx++] = '\n';
    fwrite(outputBuffer_, 1, static_cast<size_t>(idx), stdout);
    fflush(stdout);
}

bool MarketDataClient::isRawLogEnabled() {
    const char* env = getenv("RAW_LOG");
    if (!env) return false;
    return (std::string(env) == "true" || std::string(env) == "1");
}

bool MarketDataClient::isPrintCounterEnabled() {
    const char* env = getenv("PRINT_COUNTER");
    if (!env) return false;
    return (std::string(env) == "true" || std::string(env) == "1");
}

int MarketDataClient::firstNonWhitespace(std::string_view s, int len) {
    for (int i = 0; i < len; i++) {
        char c = s[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return i;
    }
    return -1;
}

int MarketDataClient::appendSeparator(char* out, int idx) {
    out[idx++] = ',';
    out[idx++] = ' ';
    return idx;
}
