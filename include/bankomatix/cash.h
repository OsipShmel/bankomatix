#ifndef BANKOMATIX_CASH_H
#define BANKOMATIX_CASH_H

#include <cstdint>
#include <map>
#include <optional>

namespace bankomatix {

using Money = std::int64_t;
using Quantity = std::int64_t;

// Perhaps, I should have done this not like this. But i couldn't be bothered,
// and for task like this, this is not really necessary imho
// (valute denomination changes really rarely :)) )
enum class Denomination {
    Rub1 = 1,
    Rub2 = 2,
    Rub5 = 5,
    Rub10 = 10,
    Rub50 = 50,
    Rub100 = 100,
    Rub200 = 200,
    Rub500 = 500,
    Rub1000 = 1000,
    Rub2000 = 2000,
    Rub5000 = 5000
};

// Counts by face value. Omitted denominations have a count of zero.
using CashBreakdown = std::map<Denomination, Quantity>;

bool isValidOperationAmount(Money amount);
std::optional<Denomination> denominationFromValue(Money value);
std::optional<Money> cashTotal(const CashBreakdown& cash);

/// Prefers fewer coins, then fewer pieces, among exact payouts.
std::optional<CashBreakdown> planWithdrawal(Money amount, const CashBreakdown& available);

} // namespace bankomatix

#endif
