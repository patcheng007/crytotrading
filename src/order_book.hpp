#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

// Port of Java's OrderBook.java.
// Map mode:  std::map (sorted) replaces fastutil's heap+hashmap with lazy deletion.
// Array mode: direct price-level arrays, enabled via env vars (see ArrayConfig).
class OrderBook {
public:
    static constexpr int MAX_LEVELS = 5'000'000;

    struct BestQuote {
        int64_t bidPrice = 0;
        int64_t bidQty   = 0;
        int64_t askPrice = 0;
        int64_t askQty   = 0;
    };

    OrderBook();

    void update(int side, int64_t price, int64_t remaining);
    bool bestQuote(BestQuote& out) const;

private:
    // Map mode: highest bid first, lowest ask first
    std::map<int64_t, int64_t, std::greater<int64_t>> bids_;
    std::map<int64_t, int64_t>                        asks_;

    // Array mode (optional; enabled by ORDERBOOK_ARRAY=true env var)
    bool    arrayMode_   = false;
    int64_t minPrice_    = 0;
    int     tickSize_    = 1;
    int     maxIndex_    = -1;
    std::vector<int64_t> bidQtyByLevel_;
    std::vector<int64_t> askQtyByLevel_;
    int bestBidIdx_ = -1;
    int bestAskIdx_ = -1;

    void updateMap(int side, int64_t price, int64_t remaining);
    void updateArray(int side, int64_t price, int64_t remaining);
    int     indexFor(int64_t price) const;
    int64_t priceAt(int idx) const;
    int scanBid(int start) const;
    int scanAsk(int start) const;

    // Array mode config read from environment variables:
    //   ORDERBOOK_ARRAY=true, ORDERBOOK_MIN_PRICE, ORDERBOOK_MAX_PRICE, ORDERBOOK_TICK
    struct ArrayConfig {
        bool    enabled;
        int64_t minPrice;
        int     tickSize;
        int     levels;
        int     maxIndex;
        static ArrayConfig fromEnv();
    };
};
