#pragma once
#include <cstdint>
#include <string_view>

class OrderBook;

// Zero-allocation JSON parser for Gemini market-data events.
// Port of Java's GeminiUpdateParser.java.
class GeminiUpdateParser {
public:
    bool applyUpdate(std::string_view payload, int start, int end, OrderBook& book);

private:
    int parseEvent(std::string_view s, int i, int end, OrderBook& book);

    static int  skipToValue   (std::string_view s, int i, int end);
    static int  skipWhitespace(std::string_view s, int i, int end);
    static bool matchKey  (std::string_view s, int start, int end, std::string_view key);
    static bool matchValue(std::string_view s, int start, int end, std::string_view val);
    static int  indexOf(std::string_view s, std::string_view needle, int from, int end);
    static int  indexOf(std::string_view s, char ch, int from, int end);
};
