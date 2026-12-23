#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace cryptomatch {

enum class Side {
    Buy,
    Sell
};

enum class OrderType {
    Limit,
    Market
};

enum class OrderState {
    Filled,
    Resting,
    PartiallyFilledResting,
    Expired,
    PartiallyFilledExpired
};

struct Order {
    std::string id;
    std::string pair;
    Side side;
    OrderType type;
    std::int64_t priceTicks;
    std::int64_t quantityAtoms;
};

struct Trade {
    std::string pair;
    std::string makerId;
    std::string takerId;
    std::int64_t priceTicks;
    std::int64_t quantityAtoms;
    std::int64_t makerFeeQuoteAtoms;
    std::int64_t takerFeeQuoteAtoms;
};

struct OrderResult {
    OrderState state;
    std::int64_t filledAtoms;
    std::int64_t remainingAtoms;
    std::vector<Trade> trades;
};

struct CancelResult {
    bool cancelled;
    std::string pair;
};

class OrderBook {
public:
    static constexpr int PriceDecimals = 2;
    static constexpr int QuantityDecimals = 8;

    explicit OrderBook(std::vector<std::string> supportedPairs = {
        "BTC/USDT",
        "ETH/USDT"
    }, int feeBasisPoints = 10);

    OrderResult submit(const Order& order);
    CancelResult cancel(const std::string& id);

    static std::int64_t parseDecimal(const std::string& text, int decimals);
    static std::string formatDecimal(std::int64_t value, int decimals);
    static std::string stateName(OrderState state);

private:
    struct RestingOrder {
        Order order;
        std::int64_t remainingAtoms;
    };

    struct PairBook {
        std::map<std::int64_t, std::deque<RestingOrder>> bids;
        std::map<std::int64_t, std::deque<RestingOrder>> asks;
    };

    struct ActiveOrder {
        std::string pair;
        Side side;
        std::int64_t priceTicks;
    };

    std::map<std::string, PairBook> books_;
    std::map<std::string, ActiveOrder> activeOrders_;
    std::set<std::string> usedIds_;
    int feeBasisPoints_;

    std::int64_t feeForTrade(std::int64_t priceTicks, std::int64_t quantityAtoms) const;
};

} // namespace cryptomatch
