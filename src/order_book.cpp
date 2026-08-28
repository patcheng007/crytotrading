#include "order_book.hpp"
#include <cstdlib>
#include <stdexcept>
#include <string>

// ── ArrayConfig ──────────────────────────────────────────────────────────────

static int64_t parseLongEnv(const char* key, int64_t def) {
    const char* s = getenv(key);
    if (!s || *s == '\0') return def;
    try { return std::stoll(s); } catch (...) { return def; }
}

OrderBook::ArrayConfig OrderBook::ArrayConfig::fromEnv() {
    const char* enabled = getenv("ORDERBOOK_ARRAY");
    if (!enabled || std::string(enabled) != "true") {
        return {false, 0, 1, 0, -1};
    }
    int64_t minP = parseLongEnv("ORDERBOOK_MIN_PRICE", 0);
    int64_t maxP = parseLongEnv("ORDERBOOK_MAX_PRICE", 0);
    int     tick = static_cast<int>(parseLongEnv("ORDERBOOK_TICK", 1));
    if (tick <= 0 || maxP <= minP) return {false, 0, 1, 0, -1};
    int64_t levelsLong = (maxP - minP) / tick + 1;
    if (levelsLong <= 0 || levelsLong > MAX_LEVELS) return {false, 0, 1, 0, -1};
    return {true, minP, tick, static_cast<int>(levelsLong), static_cast<int>(levelsLong - 1)};
}

// ── OrderBook ────────────────────────────────────────────────────────────────

OrderBook::OrderBook() {
    auto cfg = ArrayConfig::fromEnv();
    if (cfg.enabled) {
        arrayMode_ = true;
        minPrice_  = cfg.minPrice;
        tickSize_  = cfg.tickSize;
        maxIndex_  = cfg.maxIndex;
        bidQtyByLevel_.assign(cfg.levels, 0LL);
        askQtyByLevel_.assign(cfg.levels, 0LL);
    }
}

void OrderBook::update(int side, int64_t price, int64_t remaining) {
    if (arrayMode_) updateArray(side, price, remaining);
    else            updateMap(side, price, remaining);
}

void OrderBook::updateMap(int side, int64_t price, int64_t remaining) {
    if (side > 0) {
        if (remaining == 0) bids_.erase(price);
        else                bids_[price] = remaining;
    } else {
        if (remaining == 0) asks_.erase(price);
        else                asks_[price] = remaining;
    }
}

bool OrderBook::bestQuote(BestQuote& out) const {
    if (arrayMode_) {
        if (bestBidIdx_ < 0 || bestAskIdx_ < 0) return false;
        out.bidPrice = priceAt(bestBidIdx_);
        out.bidQty   = bidQtyByLevel_[bestBidIdx_];
        out.askPrice = priceAt(bestAskIdx_);
        out.askQty   = askQtyByLevel_[bestAskIdx_];
        return true;
    }
    if (bids_.empty() || asks_.empty()) return false;
    const auto& [bp, bq] = *bids_.begin();
    const auto& [ap, aq] = *asks_.begin();
    out.bidPrice = bp; out.bidQty = bq;
    out.askPrice = ap; out.askQty = aq;
    return true;
}

void OrderBook::updateArray(int side, int64_t price, int64_t remaining) {
    int idx = indexFor(price);
    if (idx < 0) return;

    if (side > 0) {
        bidQtyByLevel_[idx] = remaining;
        if (remaining == 0) {
            if (idx == bestBidIdx_) bestBidIdx_ = scanBid(idx - 1);
        } else {
            if (idx > bestBidIdx_) bestBidIdx_ = idx;
            else if (bestBidIdx_ < 0) bestBidIdx_ = idx;
        }
    } else {
        askQtyByLevel_[idx] = remaining;
        if (remaining == 0) {
            if (idx == bestAskIdx_) bestAskIdx_ = scanAsk(idx + 1);
        } else {
            if (bestAskIdx_ < 0 || idx < bestAskIdx_) bestAskIdx_ = idx;
        }
    }
}

int OrderBook::indexFor(int64_t price) const {
    int64_t delta = price - minPrice_;
    if (delta < 0 || delta % tickSize_ != 0) return -1;
    int64_t idx = delta / tickSize_;
    if (idx < 0 || idx > maxIndex_) return -1;
    return static_cast<int>(idx);
}

int64_t OrderBook::priceAt(int idx) const {
    return minPrice_ + static_cast<int64_t>(idx) * tickSize_;
}

int OrderBook::scanBid(int start) const {
    for (int i = start; i >= 0; i--)
        if (bidQtyByLevel_[i] != 0) return i;
    return -1;
}

int OrderBook::scanAsk(int start) const {
    for (int i = start; i <= maxIndex_; i++)
        if (askQtyByLevel_[i] != 0) return i;
    return -1;
}
