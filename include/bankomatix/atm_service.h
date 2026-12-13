#ifndef BANKOMATIX_ATM_SERVICE_H
#define BANKOMATIX_ATM_SERVICE_H

#include "bankomatix/state_store.h"

#include <string>
#include <variant>

namespace bankomatix {

enum class AtmError {
    InvalidCredentials,
    UnknownAccount,
    InvalidAmount,
    InsufficientFunds,
    CannotDispenseExactAmount,
    InvalidOperation,
    StorageFailure
};

using LoginResult = std::variant<AccountId, AtmError>;
using BalanceResult = std::variant<Money, AtmError>;
using WithdrawalPreview = std::variant<CashBreakdown, AtmError>;
using OperationResult = std::variant<OperationRecord, AtmError>;

/// Executes commands against the latest state. The caller owns the session.
class AtmService {
public:
    explicit AtmService(IStateStore& store) noexcept;

    [[nodiscard]] LoginResult login(const AccountId& accountId, const std::string& pin) const;
    [[nodiscard]] BalanceResult balance(const AccountId& accountId) const;
    [[nodiscard]] WithdrawalPreview previewWithdrawal(const AccountId& accountId, Money amount) const;
    [[nodiscard]] OperationResult withdraw(const AccountId& accountId, Money amount);
    [[nodiscard]] OperationResult deposit(const AccountId& accountId, const CashBreakdown& cash);

private:
    [[nodiscard]] OperationResult completeOperation(AtmState& state, OperationKind kind,
                                                    const AccountId& accountId, Money amount, CashBreakdown cash);

    IStateStore& store_;
};

} // namespace bankomatix

#endif
