#ifndef BANKOMATIX_ATM_STATE_H
#define BANKOMATIX_ATM_STATE_H

#include "bankomatix/cash.h"

#include <cstdint>
#include <map>
#include <string>

namespace bankomatix {

using AccountId = std::string;

struct Account {
    std::string pin;
    Money balance = 0;
};

enum class OperationKind { Deposit, Withdraw };

// The committed change needed to reconstruct an operation.
struct OperationRecord {
    std::uint64_t id;
    OperationKind kind;
    AccountId accountId;
    Money amount;
    CashBreakdown cash;
};

// Current balances and cash reconstructed from the journal.
struct AtmState {
    std::map<AccountId, Account> accounts;
    CashBreakdown cash;
    std::uint64_t lastOperationId = 0;
};

// Checks the entire operation before mutating state.
bool applyOperation(AtmState& state, const OperationRecord& record);

} // namespace bankomatix

#endif
