#include "cryptomatch/order_book.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using cryptomatch::Order;
using cryptomatch::OrderBook;
using cryptomatch::OrderType;
using cryptomatch::Side;

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream stream(line);
    std::string field;
    while (std::getline(stream, field, ',')) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == ',') {
        fields.emplace_back();
    }
    return fields;
}

void requireEmpty(const std::vector<std::string>& fields, std::size_t first) {
    for (std::size_t i = first; i < fields.size(); ++i) {
        if (!fields[i].empty()) {
            throw std::invalid_argument("unexpected field for CANCEL record");
        }
    }
}

void printTrade(const cryptomatch::Trade& trade) {
    std::cout << "TRADE," << trade.pair << ",," << trade.makerId << ',' << trade.takerId
        << ",," << OrderBook::formatDecimal(trade.priceTicks, OrderBook::PriceDecimals) << ','
        << OrderBook::formatDecimal(trade.quantityAtoms, OrderBook::QuantityDecimals)
        << ",,,"
        << OrderBook::formatDecimal(trade.makerFeeQuoteAtoms, OrderBook::QuantityDecimals) << ','
        << OrderBook::formatDecimal(trade.takerFeeQuoteAtoms, OrderBook::QuantityDecimals) << '\n';
}

void printUsage(const char* executable) {
    std::cout << "Usage: " << executable << " [orders.csv]\n"
        << "Reads LIMIT, MARKET and CANCEL records and prints matches and order states.\n";
}

int run(const std::string& filename) {
    std::ifstream input(filename);
    if (!input) {
        throw std::runtime_error("cannot open input file: " + filename);
    }

    OrderBook book;
    std::string line;
    std::size_t lineNumber = 0;
    bool headerRead = false;

    std::cout << "event,pair,id,maker_id,taker_id,state,price,quantity,filled,remaining,"
        << "maker_fee_quote,taker_fee_quote\n";
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!headerRead && line.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            line.erase(0, 3);
        }
        if (line.empty()) {
            continue;
        }

        try {
            const auto fields = splitCsvLine(line);
            if (!headerRead) {
                if (fields != std::vector<std::string>{
                        "type", "id", "pair", "side", "price", "quantity"}) {
                    throw std::invalid_argument(
                        "expected header: type,id,pair,side,price,quantity");
                }
                headerRead = true;
                continue;
            }
            if (fields.size() != 6) {
                throw std::invalid_argument("expected exactly 6 CSV fields");
            }

            if (fields[0] == "CANCEL") {
                requireEmpty(fields, 2);
                if (fields[1].empty()) {
                    throw std::invalid_argument("CANCEL requires an order ID");
                }
                const auto result = book.cancel(fields[1]);
                std::cout << "CANCEL," << result.pair << ',' << fields[1]
                    << ",,," << (result.cancelled ? "CANCELLED" : "NOT_FOUND")
                    << ",,,,,,\n";
                continue;
            }

            Order order;
            order.id = fields[1];
            order.pair = fields[2];
            if (fields[0] == "LIMIT") {
                order.type = OrderType::Limit;
                order.priceTicks = OrderBook::parseDecimal(
                    fields[4], OrderBook::PriceDecimals);
            } else if (fields[0] == "MARKET") {
                order.type = OrderType::Market;
                if (!fields[4].empty()) {
                    throw std::invalid_argument("MARKET price must be empty");
                }
                order.priceTicks = 0;
            } else {
                throw std::invalid_argument("unknown order type: " + fields[0]);
            }

            if (fields[3] == "BUY") {
                order.side = Side::Buy;
            } else if (fields[3] == "SELL") {
                order.side = Side::Sell;
            } else {
                throw std::invalid_argument("side must be BUY or SELL");
            }
            order.quantityAtoms = OrderBook::parseDecimal(
                fields[5], OrderBook::QuantityDecimals);

            const auto result = book.submit(order);
            for (const auto& trade : result.trades) {
                printTrade(trade);
            }
            std::cout << "ORDER," << order.pair << ',' << order.id << ",,,"
                << OrderBook::stateName(result.state) << ",,,"
                << OrderBook::formatDecimal(result.filledAtoms, OrderBook::QuantityDecimals) << ','
                << OrderBook::formatDecimal(result.remainingAtoms, OrderBook::QuantityDecimals)
                << ",,\n";
        } catch (const std::exception& error) {
            throw std::runtime_error(
                "line " + std::to_string(lineNumber) + ": " + error.what());
        }
    }

    if (!headerRead) {
        throw std::runtime_error("input file is empty");
    }
    if (input.bad()) {
        throw std::runtime_error("error while reading input file: " + filename);
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc > 2) {
        printUsage(argv[0]);
        return 2;
    }
    if (argc == 2 && std::string(argv[1]) == "--help") {
        printUsage(argv[0]);
        return 0;
    }

    const std::string filename = argc == 2 ? argv[1] : "examples/orders.csv";
    try {
        return run(filename);
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
