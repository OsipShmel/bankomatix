#include "bankomatix/cash.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace bankomatix {
namespace {

constexpr Money operationLimit = 50'000;
constexpr std::array<Denomination, 11> denominations{
    Denomination::Rub1, Denomination::Rub2, Denomination::Rub5, Denomination::Rub10,
    Denomination::Rub50, Denomination::Rub100, Denomination::Rub200, Denomination::Rub500,
    Denomination::Rub1000, Denomination::Rub2000, Denomination::Rub5000
};

struct CashGroup {
    Denomination denomination;
    Quantity pieces;
    std::size_t value;
    Quantity coins;
};

// Calculates the denominations to be dispensed.
// Binary groups represent every usable count with logarithmically many choices.
std::vector<CashGroup> splitStock(Money amount, const CashBreakdown& available) {
    std::vector<CashGroup> groups;
    for (const auto& [denomination, count] : available) {
        const Money value = static_cast<Money>(denomination);
        if (!denominationFromValue(value) || count < 0) {
            return {};
        }
        Quantity remaining = std::min(count, amount / value);
        for (Quantity power = 1; remaining > 0; power *= 2) {
            const Quantity pieces = std::min(power, remaining);
            const std::size_t groupValue = static_cast<std::size_t>(value * pieces);
            const Quantity coins = denomination <= Denomination::Rub10 ? pieces : 0;
            groups.push_back({denomination, pieces, groupValue, coins});
            remaining -= pieces;
        }
    }
    return groups;
}

} // namespace

bool isValidOperationAmount(Money amount) {
    return amount > 0 && amount <= operationLimit;
}

std::optional<Denomination> denominationFromValue(Money value) {
    for (Denomination denomination : denominations) {
        if (static_cast<Money>(denomination) == value) {
            return denomination;
        }
    }
    return std::nullopt;
}

std::optional<Money> cashTotal(const CashBreakdown& cash) {
    Money total = 0;
    for (const auto& [denomination, count] : cash) {
        const Money value = static_cast<Money>(denomination);
        if (!denominationFromValue(value) || count < 0 || count > (std::numeric_limits<Money>::max() - total) / value) {
            return std::nullopt;
        }
        total += count * value;
    }
    return total;
}

std::optional<CashBreakdown> planWithdrawal(Money amount, const CashBreakdown& available) {
    if (!isValidOperationAmount(amount)) {
        return std::nullopt;
    }

    const std::vector<CashGroup> groups = splitStock(amount, available);
    const std::size_t target = static_cast<std::size_t>(amount);
    const std::size_t sumCount = target + 1;
    using Cost = std::pair<Quantity, Quantity>;
    const Cost unreachable{operationLimit + 1, operationLimit + 1};
    std::vector<Cost> best(sumCount, unreachable);
    std::vector<std::vector<bool>> selected(groups.size(), std::vector<bool>(sumCount));
    best[0] = {0, 0};

    for (std::size_t index = 0; index < groups.size(); ++index) {
        const CashGroup& group = groups[index];
        // Descending sums keep each group available exactly once.
        for (std::size_t sum = target; sum >= group.value; --sum) {
            const Cost& previous = best[sum - group.value];
            if (previous == unreachable) {
                continue;
            }
            const Cost candidate{previous.first + group.coins, previous.second + group.pieces};
            if (candidate < best[sum]) {
                best[sum] = candidate;
                selected[index][sum] = true;
            }
        }
    }

    if (best[target] == unreachable) {
        return std::nullopt;
    }

    CashBreakdown result;
    std::size_t remaining = target;
    for (std::size_t index = groups.size(); index > 0 && remaining > 0; --index) {
        const CashGroup& group = groups[index - 1];
        if (selected[index - 1][remaining]) {
            result[group.denomination] += group.pieces;
            remaining -= group.value;
        }
    }
    return result;
}

} // namespace bankomatix
