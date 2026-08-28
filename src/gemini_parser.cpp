#include "gemini_parser.hpp"
#include "fixed_point.hpp"
#include "order_book.hpp"
#include <algorithm>

static constexpr std::string_view TYPE_UPDATE = "\"type\":\"update\"";
static constexpr std::string_view EVENTS_KEY  = "\"events\"";

bool GeminiUpdateParser::applyUpdate(std::string_view payload, int start, int end,
                                     OrderBook& book) {
    if (start >= end || payload[start] != '{') return false;
    if (indexOf(payload, TYPE_UPDATE, start, end) < 0) return false;

    int eventsIdx = indexOf(payload, EVENTS_KEY, start, end);
    if (eventsIdx < 0) return false;

    int i = eventsIdx + static_cast<int>(EVENTS_KEY.size());
    i = skipToValue(payload, i, end);
    i = skipWhitespace(payload, i, end);
    if (i >= end) return false;

    if (payload[i] != '[') {
        i = indexOf(payload, '[', i, end);
        if (i < 0) return false;
    }
    i++;  // skip '['

    while (i < end) {
        char c = payload[i];
        if (c == '{') { i = parseEvent(payload, i + 1, end, book); continue; }
        if (c == ']') break;
        i++;
    }
    return true;
}

int GeminiUpdateParser::parseEvent(std::string_view s, int i, int end, OrderBook& book) {
    bool    isChange    = false;
    int     side        = 0;
    int64_t price       = 0;
    int64_t remaining   = 0;
    bool    hasPrice    = false;
    bool    hasRemaining= false;

    while (i < end) {
        char c = s[i];
        if (c == '"') {
            int keyStart = i + 1;
            int keyEnd   = indexOf(s, '"', keyStart, end);
            if (keyEnd < 0) return end;
            i = keyEnd + 1;
            i = skipToValue(s, i, end);
            if (i >= end) return end;
            i = skipWhitespace(s, i, end);
            if (i >= end) return end;
            if (s[i] == '"') {
                int valStart = i + 1;
                int valEnd   = indexOf(s, '"', valStart, end);
                if (valEnd < 0) return end;
                if (matchKey(s, keyStart, keyEnd, "type")) {
                    isChange = matchValue(s, valStart, valEnd, "change");
                } else if (matchKey(s, keyStart, keyEnd, "side")) {
                    if      (matchValue(s, valStart, valEnd, "bid")) side =  1;
                    else if (matchValue(s, valStart, valEnd, "ask")) side = -1;
                } else if (matchKey(s, keyStart, keyEnd, "price")) {
                    price    = FixedPoint::parsePrice(s, valStart, valEnd);
                    hasPrice = true;
                } else if (matchKey(s, keyStart, keyEnd, "remaining")) {
                    remaining    = FixedPoint::parseQty(s, valStart, valEnd);
                    hasRemaining = true;
                }
                i = valEnd + 1;
                continue;
            }
        }
        if (c == '}') {
            if (isChange && side != 0 && hasPrice && hasRemaining)
                book.update(side, price, remaining);
            return i + 1;
        }
        i++;
    }
    return end;
}

int GeminiUpdateParser::skipToValue(std::string_view s, int i, int end) {
    while (i < end) { if (s[i] == ':') return i + 1; i++; }
    return end;
}

int GeminiUpdateParser::skipWhitespace(std::string_view s, int i, int end) {
    while (i < end) {
        char c = s[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return i;
        i++;
    }
    return end;
}

bool GeminiUpdateParser::matchKey(std::string_view s, int start, int end,
                                  std::string_view key) {
    int len = end - start;
    if (len != static_cast<int>(key.size())) return false;
    for (int i = 0; i < len; i++) if (s[start + i] != key[i]) return false;
    return true;
}

bool GeminiUpdateParser::matchValue(std::string_view s, int start, int end,
                                    std::string_view val) {
    return matchKey(s, start, end, val);
}

int GeminiUpdateParser::indexOf(std::string_view s, std::string_view needle,
                                int from, int end) {
    if (from < 0) from = 0;
    int nlen = static_cast<int>(needle.size());
    if (nlen == 0) return from;
    int max = end - nlen;
    for (int i = from; i <= max; i++) {
        int j = 0;
        while (j < nlen && s[i + j] == needle[j]) j++;
        if (j == nlen) return i;
    }
    return -1;
}

int GeminiUpdateParser::indexOf(std::string_view s, char ch, int from, int end) {
    for (int i = std::max(0, from); i < end; i++)
        if (s[i] == ch) return i;
    return -1;
}
