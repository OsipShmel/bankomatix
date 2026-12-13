#include "bankomatix/atm_state.h"

#include <limits>

namespace bankomatix {

bool applyOperation(AtmState& state, const OperationRecord& record) {
    if (state.lastOperationId == std::numeric_limits<std::uint64_t>::max() ||
        record.id != state.lastOperationId + 1 || !isValidOperationAmount(record.amount) ||
        cashTotal(record.cash) != record.amount) {
        return false;
    }

    const auto account = state.accounts.find(record.accountId);
    if (account == state.accounts.end() || account->second.balance < 0) {
        return false;
    }

    Money& balance = account->second.balance;
    const bool deposit = record.kind == OperationKind::Deposit;
    if ((!deposit && record.kind != OperationKind::Withdraw) ||
        (deposit && balance > std::numeric_limits<Money>::max() - record.amount) ||
        (!deposit && balance < record.amount)) {
        return false;
    }

    for (const auto& [denomination, count] : record.cash) {
        const auto stock = state.cash.find(denomination);
        const Quantity available = stock == state.cash.end() ? 0 : stock->second;
        if (available < 0 || (deposit && available > std::numeric_limits<Quantity>::max() - count) ||
            (!deposit && available < count)) {
            return false;
        }
    }

    for (const auto& [denomination, count] : record.cash) {
        if (count == 0) {
            continue;
        }
        if (deposit) {
            state.cash[denomination] += count;
        } else {
            const auto stock = state.cash.find(denomination);
            stock->second -= count;
            if (stock->second == 0) {
                state.cash.erase(stock);
            }
        }
    }
    balance += deposit ? record.amount : -record.amount;
    state.lastOperationId = record.id;
    return true;
}

} // namespace bankomatix
