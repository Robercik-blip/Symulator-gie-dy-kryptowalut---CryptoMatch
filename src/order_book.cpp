#include "cryptomatch/order_book.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cryptomatch {
namespace {

std::int64_t powerOfTen(int exponent) {
    if (exponent < 0 || exponent > 18) {
        throw std::invalid_argument("decimal precision must be between 0 and 18");
    }

    std::int64_t result = 1;
    for (int i = 0; i < exponent; ++i) {
        result *= 10;
    }
    return result;
}

std::int64_t checkedProduct(std::int64_t left, std::int64_t right) {
    if (left < 0 || right < 0 ||
        (left != 0 && right > std::numeric_limits<std::int64_t>::max() / left)) {
        throw std::overflow_error("order value is too large");
    }
    return left * right;
}

std::int64_t checkedSum(std::int64_t left, std::int64_t right) {
    if (right < 0 || left > std::numeric_limits<std::int64_t>::max() - right) {
        throw std::overflow_error("order value is too large");
    }
    return left + right;
}

} // namespace

OrderBook::OrderBook(std::vector<std::string> supportedPairs, int feeBasisPoints)
    : feeBasisPoints_(feeBasisPoints) {
    if (feeBasisPoints_ < 0 || feeBasisPoints_ > 10000) {
        throw std::invalid_argument("fee must be between 0 and 10000 basis points");
    }
    if (supportedPairs.empty()) {
        throw std::invalid_argument("at least one trading pair is required");
    }
    for (const auto& pair : supportedPairs) {
        if (pair.empty() || !books_.emplace(pair, PairBook{}).second) {
            throw std::invalid_argument("trading pairs must be non-empty and unique");
        }
    }
}

OrderResult OrderBook::submit(const Order& order) {
    if (order.id.empty()) {
        throw std::invalid_argument("order ID cannot be empty");
    }
    if (books_.find(order.pair) == books_.end()) {
        throw std::invalid_argument("unsupported trading pair: " + order.pair);
    }
    if (order.quantityAtoms <= 0) {
        throw std::invalid_argument("quantity must be positive");
    }
    if ((order.type == OrderType::Limit && order.priceTicks <= 0) ||
        (order.type == OrderType::Market && order.priceTicks != 0)) {
        throw std::invalid_argument("invalid price for order type");
    }
    if (usedIds_.find(order.id) != usedIds_.end()) {
        throw std::invalid_argument("order ID has already been used: " + order.id);
    }
    usedIds_.insert(order.id);

    PairBook& book = books_.at(order.pair);
    std::int64_t remaining = order.quantityAtoms;
    std::int64_t filled = 0;
    std::vector<Trade> trades;

    const bool isBuy = order.side == Side::Buy;
    while (remaining > 0) {
        if ((isBuy && book.asks.empty()) || (!isBuy && book.bids.empty())) {
            break;
        }

        auto& opposite = isBuy ? book.asks : book.bids;
        auto level = isBuy ? book.asks.begin() : std::prev(book.bids.end());
        const bool crosses = order.type == OrderType::Market ||
            (isBuy ? order.priceTicks >= level->first : order.priceTicks <= level->first);
        if (!crosses) {
            break;
        }

        RestingOrder& maker = level->second.front();
        const std::int64_t traded = std::min(remaining, maker.remainingAtoms);
        const std::int64_t fee = feeForTrade(level->first, traded);
        trades.push_back({
            order.pair,
            maker.order.id,
            order.id,
            level->first,
            traded,
            fee,
            fee
        });

        remaining -= traded;
        filled += traded;
        maker.remainingAtoms -= traded;
        if (maker.remainingAtoms == 0) {
            activeOrders_.erase(maker.order.id);
            level->second.pop_front();
            if (level->second.empty()) {
                opposite.erase(level);
            }
        }
    }

    OrderState state;
    if (remaining == 0) {
        state = OrderState::Filled;
    } else if (order.type == OrderType::Market) {
        state = filled == 0 ? OrderState::Expired : OrderState::PartiallyFilledExpired;
    } else {
        auto& levels = isBuy ? book.bids : book.asks;
        levels[order.priceTicks].push_back({order, remaining});
        activeOrders_.emplace(
            order.id, ActiveOrder{order.pair, order.side, order.priceTicks});
        state = filled == 0
            ? OrderState::Resting
            : OrderState::PartiallyFilledResting;
    }

    return {state, filled, remaining, std::move(trades)};
}

CancelResult OrderBook::cancel(const std::string& id) {
    auto active = activeOrders_.find(id);
    if (active == activeOrders_.end()) {
        return {false, ""};
    }

    const ActiveOrder info = active->second;
    PairBook& book = books_.at(info.pair);
    auto& levels = info.side == Side::Buy ? book.bids : book.asks;
    auto level = levels.find(info.priceTicks);
    if (level == levels.end()) {
        throw std::logic_error("active order is missing from its price level");
    }

    auto& queue = level->second;
    auto resting = std::find_if(queue.begin(), queue.end(), [&id](const RestingOrder& order) {
        return order.order.id == id;
    });
    if (resting == queue.end()) {
        throw std::logic_error("active order is missing from its queue");
    }
    queue.erase(resting);
    if (queue.empty()) {
        levels.erase(level);
    }
    activeOrders_.erase(active);
    return {true, info.pair};
}

std::int64_t OrderBook::parseDecimal(const std::string& text, int decimals) {
    if (text.empty()) {
        throw std::invalid_argument("decimal value cannot be empty");
    }
    const std::int64_t scale = powerOfTen(decimals);
    const std::int64_t maximum = std::numeric_limits<std::int64_t>::max();
    std::int64_t whole = 0;
    std::int64_t fraction = 0;
    int fractionDigits = 0;
    bool afterPoint = false;
    bool sawDigit = false;

    for (const char character : text) {
        if (character == '.' && !afterPoint) {
            afterPoint = true;
            continue;
        }
        if (character < '0' || character > '9') {
            throw std::invalid_argument("invalid decimal value: " + text);
        }
        sawDigit = true;
        const int digit = character - '0';
        if (!afterPoint) {
            if (whole > (maximum - digit) / 10) {
                throw std::overflow_error("decimal value is too large");
            }
            whole = whole * 10 + digit;
        } else {
            if (fractionDigits == decimals) {
                throw std::invalid_argument("too many decimal places: " + text);
            }
            fraction = fraction * 10 + digit;
            ++fractionDigits;
        }
    }

    if (!sawDigit || text.back() == '.') {
        throw std::invalid_argument("invalid decimal value: " + text);
    }
    while (fractionDigits < decimals) {
        fraction *= 10;
        ++fractionDigits;
    }
    if (whole > (maximum - fraction) / scale) {
        throw std::overflow_error("decimal value is too large");
    }
    return whole * scale + fraction;
}

std::string OrderBook::formatDecimal(std::int64_t value, int decimals) {
    if (value < 0) {
        throw std::invalid_argument("cannot format a negative value");
    }
    const std::int64_t scale = powerOfTen(decimals);
    const std::int64_t whole = value / scale;
    if (decimals == 0) {
        return std::to_string(whole);
    }

    std::string fraction = std::to_string(value % scale);
    fraction.insert(fraction.begin(), static_cast<std::size_t>(decimals) - fraction.size(), '0');
    return std::to_string(whole) + "." + fraction;
}

std::string OrderBook::stateName(OrderState state) {
    switch (state) {
    case OrderState::Filled:
        return "FILLED";
    case OrderState::Resting:
        return "RESTING";
    case OrderState::PartiallyFilledResting:
        return "PARTIALLY_FILLED_RESTING";
    case OrderState::Expired:
        return "EXPIRED";
    case OrderState::PartiallyFilledExpired:
        return "PARTIALLY_FILLED_EXPIRED";
    }
    throw std::logic_error("unknown order state");
}

std::int64_t OrderBook::feeForTrade(std::int64_t priceTicks, std::int64_t quantityAtoms) const {
    const std::int64_t priceRemainder = priceTicks % 100;
    const std::int64_t quantityRemainder = quantityAtoms % 100;
    std::int64_t quoteAtoms = checkedProduct(priceTicks / 100, quantityAtoms);
    quoteAtoms = checkedSum(
        quoteAtoms, checkedProduct(priceRemainder, quantityAtoms / 100));
    quoteAtoms = checkedSum(
        quoteAtoms, (priceRemainder * quantityRemainder) / 100);
    const std::int64_t whole = quoteAtoms / 10000;
    const std::int64_t remainder = quoteAtoms % 10000;
    return whole * feeBasisPoints_ + (remainder * feeBasisPoints_) / 10000;
}

} // namespace cryptomatch
