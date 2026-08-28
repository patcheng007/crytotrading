#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

// Fixed-point arithmetic: price uses 2 decimal places, qty uses 8.
// Port of Java's FixedPoint.java.
struct FixedPoint {
    static std::string formatPrice(int64_t price) { return format(price, 2); }
    static std::string formatQty(int64_t qty)     { return format(qty, 8);   }

    // Write to pre-allocated char buffer; return new offset.
    static int formatPrice(char* out, int offset, int64_t price) {
        return formatTo(out, offset, price, 2);
    }
    static int formatQty(char* out, int offset, int64_t qty) {
        return formatTo(out, offset, qty, 8);
    }

    static int64_t parsePrice(std::string_view s, int start, int end) {
        return parseDecimal(s, start, end, 2);
    }
    static int64_t parseQty(std::string_view s, int start, int end) {
        return parseDecimal(s, start, end, 8);
    }

private:
    static int64_t pow10(int exp) {
        int64_t v = 1;
        for (int i = 0; i < exp; i++) v *= 10LL;
        return v;
    }

    static int numDigits(int64_t value) {
        if (value == 0) return 1;
        int count = 0;
        while (value != 0) { value /= 10; ++count; }
        return count;
    }

    static std::string format(int64_t value, int scale) {
        int64_t abs = value < 0 ? -value : value;
        int64_t div = pow10(scale);
        int64_t whole = abs / div;
        int64_t frac  = abs % div;
        std::string s;
        s.reserve(32);
        if (value < 0) s += '-';
        s += std::to_string(whole);
        s += '.';
        int pad = scale - numDigits(frac);
        for (int i = 0; i < pad; i++) s += '0';
        s += std::to_string(frac);
        return s;
    }

    static int formatTo(char* out, int offset, int64_t value, int scale) {
        int64_t abs = value < 0 ? -value : value;
        int64_t div = pow10(scale);
        int64_t whole = abs / div;
        int64_t frac  = abs % div;
        int idx = offset;
        if (value < 0) out[idx++] = '-';
        int wd = numDigits(whole);
        // write whole digits right-to-left
        for (int i = wd - 1; i >= 0; i--) {
            out[idx + i] = static_cast<char>('0' + whole % 10);
            whole /= 10;
        }
        idx += wd;
        out[idx++] = '.';
        int64_t divisor = pow10(scale - 1);
        for (int i = 0; i < scale; i++) {
            int64_t digit = frac / divisor;
            out[idx++] = static_cast<char>('0' + digit);
            frac -= digit * divisor;
            divisor /= 10;
        }
        return idx;
    }

    static int64_t parseDecimal(std::string_view s, int start, int end, int scale) {
        int64_t integer = 0, fraction = 0;
        int fracDigits = 0;
        bool negative = false;
        int i = start;
        if (i < end && s[i] == '-') { negative = true; i++; }
        for (; i < end; i++) {
            char c = s[i];
            if (c == '.') {
                i++;
                for (; i < end; i++) {
                    c = s[i];
                    if (c < '0' || c > '9') break;
                    if (fracDigits < scale) {
                        fraction = fraction * 10 + (c - '0');
                        fracDigits++;
                    }
                }
                break;
            }
            if (c >= '0' && c <= '9') integer = integer * 10 + (c - '0');
        }
        while (fracDigits < scale) { fraction *= 10; fracDigits++; }
        int64_t val = integer * pow10(scale) + fraction;
        return negative ? -val : val;
    }
};
