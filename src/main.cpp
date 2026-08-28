#include "market_data_client.hpp"
#include "order_book.hpp"
#include <iostream>

int main() {
    const std::string host = "api.gemini.com";
    const int         port = 443;
    const std::string path = "/v1/marketdata/BTCUSD?top_of_book=false";

    try {
        OrderBook orderBook;
        MarketDataClient client(host, port, path, orderBook);
        client.connectAndRun();
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
