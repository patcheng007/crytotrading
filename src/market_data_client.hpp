#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include "gemini_parser.hpp"
#include "order_book.hpp"

// Port of Java's MarketDataClient.java.
// Env vars:
//   RAW_LOG=true        – print raw JSON payloads to stderr
//   PRINT_COUNTER=true  – print update count to stderr every 1000 updates
class MarketDataClient {
public:
    MarketDataClient(std::string host, int port, std::string path, OrderBook& orderBook);
    void connectAndRun();

    // exposed for unit testing
    void handlePayload(std::string_view payload);

private:
    std::string host_;
    int         port_;
    std::string path_;
    OrderBook&  orderBook_;
    GeminiUpdateParser parser_;
    OrderBook::BestQuote bestQuote_;

    bool    rawLogEnabled_;
    bool    printCounterEnabled_;
    int64_t updateCount_{0};
    bool    hasLast_    {false};
    int64_t lastBidPrice_{0};
    int64_t lastBidQty_  {0};
    int64_t lastAskPrice_{0};
    int64_t lastAskQty_  {0};

    char outputBuffer_[128]{};  // scratch buffer for formatted quote line

    bool shouldPrint(const OrderBook::BestQuote& quote);
    void writeQuote(const OrderBook::BestQuote& quote);

    static bool isRawLogEnabled();
    static bool isPrintCounterEnabled();
    static int  firstNonWhitespace(std::string_view s, int len);
    static int  appendSeparator(char* out, int idx);
};
