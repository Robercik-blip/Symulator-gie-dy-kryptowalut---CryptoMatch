#include "cryptomatch/order_book.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace cryptomatch;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

Order limit(const std::string& id, const std::string& pair, Side side,
    const std::string& price, const std::string& quantity) {
    return {
        id,
        pair,
        side,
        OrderType::Limit,
        OrderBook::parseDecimal(price, OrderBook::PriceDecimals),
        OrderBook::parseDecimal(quantity, OrderBook::QuantityDecimals)
    };
}

Order market(const std::string& id, const std::string& pair, Side side,
    const std::string& quantity) {
    return {
        id,
        pair,
        side,
        OrderType::Market,
        0,
        OrderBook::parseDecimal(quantity, OrderBook::QuantityDecimals)
    };
}

void testDecimalPrecision() {
    expect(OrderBook::parseDecimal("0.00000001", 8) == 1,
        "smallest supported crypto quantity should parse");
    expect(OrderBook::parseDecimal("41250.5", 2) == 4125050,
        "price should be scaled to cents");
    expect(OrderBook::formatDecimal(4125050, 2) == "41250.50",
        "price should format with fixed precision");

    bool rejected = false;
    try {
        OrderBook::parseDecimal("1.000000001", 8);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    expect(rejected, "extra decimal places must be rejected");
}

void testPriceTimePriorityAndMakerPrice() {
    OrderBook book;
    book.submit(limit("ask-1", "BTC/USDT", Side::Sell, "100.00", "0.30000000"));
    book.submit(limit("ask-2", "BTC/USDT", Side::Sell, "100.00", "0.40000000"));
    const auto result = book.submit(
        limit("buy-1", "BTC/USDT", Side::Buy, "101.00", "0.50000000"));

    expect(result.state == OrderState::Filled, "crossing limit order should fill");
    expect(result.trades.size() == 2, "one incoming order should match both FIFO asks");
    expect(result.trades[0].makerId == "ask-1", "earlier order should have time priority");
    expect(result.trades[1].makerId == "ask-2", "later order should match second");
    expect(result.trades[0].priceTicks == OrderBook::parseDecimal("100.00", 2),
        "trade should use resting maker price");
    expect(result.trades[1].quantityAtoms ==
        OrderBook::parseDecimal("0.20000000", 8), "second fill should use remaining quantity");
}

void testBetterPriceHasPriority() {
    OrderBook book;
    book.submit(limit("ask-expensive", "BTC/USDT", Side::Sell, "101.00", "1.00000000"));
    book.submit(limit("ask-cheap", "BTC/USDT", Side::Sell, "99.00", "1.00000000"));
    const auto result = book.submit(
        limit("buy", "BTC/USDT", Side::Buy, "100.00", "2.00000000"));

    expect(result.trades.size() == 1, "buy limit should stop before a non-crossing ask");
    expect(result.trades[0].makerId == "ask-cheap",
        "best ask price should take priority over an earlier worse price");
    expect(result.state == OrderState::PartiallyFilledResting,
        "unfilled limit remainder should rest after matching");
    expect(result.remainingAtoms == OrderBook::parseDecimal("1.00000000", 8),
        "resting limit result should preserve its unfilled quantity");

    OrderBook bidBook;
    bidBook.submit(limit("bid-low", "BTC/USDT", Side::Buy, "99.00", "1.0"));
    bidBook.submit(limit("bid-high", "BTC/USDT", Side::Buy, "100.00", "1.0"));
    const auto sell = bidBook.submit(market("sell", "BTC/USDT", Side::Sell, "1.0"));
    expect(sell.trades.size() == 1 && sell.trades[0].makerId == "bid-high",
        "best bid price should have priority for incoming sells");
}

void testPairIsolationAndMarketExpiry() {
    OrderBook book;
    book.submit(limit("btc-ask", "BTC/USDT", Side::Sell, "100.00", "0.20000000"));
    const auto ethBuy = book.submit(market("eth-buy", "ETH/USDT", Side::Buy, "1.00000000"));
    expect(ethBuy.state == OrderState::Expired,
        "market order on another pair must not match BTC orders");

    const auto btcBuy = book.submit(market("btc-buy", "BTC/USDT", Side::Buy, "0.50000000"));
    expect(btcBuy.state == OrderState::PartiallyFilledExpired,
        "unfilled market remainder should expire");
    expect(btcBuy.filledAtoms == OrderBook::parseDecimal("0.20000000", 8),
        "market order should fill available quantity");
    expect(btcBuy.remainingAtoms == OrderBook::parseDecimal("0.30000000", 8),
        "result should report expired remainder");
}

void testCancellationAndCommission() {
    OrderBook book;
    book.submit(limit("ask", "ETH/USDT", Side::Sell, "2000.00", "1.00000000"));
    const auto cancelled = book.cancel("ask");
    expect(cancelled.cancelled && cancelled.pair == "ETH/USDT",
        "active order should be cancellable");
    expect(!book.cancel("ask").cancelled, "cancelled order should no longer be active");

    book.submit(limit("ask-2", "ETH/USDT", Side::Sell, "2000.00", "1.00000000"));
    const auto result = book.submit(market("buy", "ETH/USDT", Side::Buy, "1.00000000"));
    expect(result.trades.size() == 1, "market order should match the remaining ask");
    expect(result.trades[0].makerFeeQuoteAtoms ==
        OrderBook::parseDecimal("2.00000000", 8), "maker fee should be 0.10% of notional");
    expect(result.trades[0].takerFeeQuoteAtoms ==
        OrderBook::parseDecimal("2.00000000", 8), "taker fee should be 0.10% of notional");
}

void testLargeNotionalFeeArithmetic() {
    OrderBook book;
    book.submit(limit(
        "large-ask", "BTC/USDT", Side::Sell, "100000.00", "100000.00000000"));
    const auto result = book.submit(
        market("large-buy", "BTC/USDT", Side::Buy, "100000.00000000"));

    expect(result.trades.size() == 1, "large valid trade should be processed");
    expect(result.trades[0].makerFeeQuoteAtoms ==
        OrderBook::parseDecimal("10000000.00000000", 8),
        "fee calculation should not overflow before scaling the notional");
}

void testInvalidOrders() {
    OrderBook book;
    bool rejected = false;
    try {
        book.submit(limit("bad", "DOGE/USDT", Side::Buy, "1.00", "1.0"));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    expect(rejected, "unsupported pair should be rejected");

    book.submit(limit("id", "BTC/USDT", Side::Buy, "10.00", "1.0"));
    rejected = false;
    try {
        book.submit(limit("id", "BTC/USDT", Side::Buy, "9.00", "1.0"));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    expect(rejected, "duplicate order ID should be rejected");
}

} // namespace

int main() {
    try {
        testDecimalPrecision();
        testPriceTimePriorityAndMakerPrice();
        testBetterPriceHasPriority();
        testPairIsolationAndMarketExpiry();
        testCancellationAndCommission();
        testLargeNotionalFeeArithmetic();
        testInvalidOrders();
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    std::cout << "All exchange tests passed.\n";
    return EXIT_SUCCESS;
}
