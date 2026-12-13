#include "bankomatix/atm_service.h"

#include <limits>
#include <utility>

namespace bankomatix {

AtmService::AtmService(IStateStore& store) noexcept : store_(store) {}

LoginResult AtmService::login(const AccountId& accountId, const std::string& pin) const {
    const LoadResult loaded = store_.load();
    const AtmState* state = std::get_if<AtmState>(&loaded);
    if (state == nullptr) {
        return AtmError::StorageFailure;
    }
    const auto account = state->accounts.find(accountId);
    if (account == state->accounts.end() || account->second.pin != pin) {
        return AtmError::InvalidCredentials;
    }
    return accountId;
}

BalanceResult AtmService::balance(const AccountId& accountId) const {
    const LoadResult loaded = store_.load();
    const AtmState* state = std::get_if<AtmState>(&loaded);
    if (state == nullptr) {
        return AtmError::StorageFailure;
    }
    const auto account = state->accounts.find(accountId);
    if (account == state->accounts.end()) {
        return AtmError::UnknownAccount;
    }
    return account->second.balance;
}

namespace {

WithdrawalPreview payoutFor(const AtmState& state, const AccountId& accountId, Money amount) {
    const std::map<AccountId, Account>::const_iterator account = state.accounts.find(accountId);
    if (account == state.accounts.end()) {
        return AtmError::UnknownAccount;
    }
    if (account->second.balance < amount) {
        return AtmError::InsufficientFunds;
    }
    std::optional<CashBreakdown> cash = planWithdrawal(amount, state.cash);
    if (!cash) {
        return AtmError::CannotDispenseExactAmount;
    }
    return std::move(*cash);
}

} // namespace

WithdrawalPreview AtmService::previewWithdrawal(const AccountId& accountId, Money amount) const {
    if (!isValidOperationAmount(amount)) {
        return AtmError::InvalidAmount;
    }
    const LoadResult loaded = store_.load();
    const AtmState* state = std::get_if<AtmState>(&loaded);
    if (state == nullptr) {
        return AtmError::StorageFailure;
    }
    return payoutFor(*state, accountId, amount);
}

OperationResult AtmService::withdraw(const AccountId& accountId, Money amount) {
    if (!isValidOperationAmount(amount)) {
        return AtmError::InvalidAmount;
    }
    LoadResult loaded = store_.load();
    AtmState* state = std::get_if<AtmState>(&loaded);
    if (state == nullptr) {
        return AtmError::StorageFailure;
    }
    WithdrawalPreview payout = payoutFor(*state, accountId, amount);
    if (const AtmError* error = std::get_if<AtmError>(&payout)) {
        return *error;
    }
    return completeOperation(*state, OperationKind::Withdraw, accountId, amount,
                             std::get<CashBreakdown>(std::move(payout)));
}

OperationResult AtmService::deposit(const AccountId& accountId, const CashBreakdown& cash) {
    const std::optional<Money> amount = cashTotal(cash);
    if (!amount || !isValidOperationAmount(*amount)) {
        return AtmError::InvalidAmount;
    }
    LoadResult loaded = store_.load();
    AtmState* state = std::get_if<AtmState>(&loaded);
    if (state == nullptr) {
        return AtmError::StorageFailure;
    }
    if (state->accounts.find(accountId) == state->accounts.end()) {
        return AtmError::UnknownAccount;
    }

    CashBreakdown accepted;
    for (const auto& [denomination, count] : cash) {
        if (count > 0) {
            accepted.emplace(denomination, count);
        }
    }
    return completeOperation(*state, OperationKind::Deposit, accountId, *amount, std::move(accepted));
}

OperationResult AtmService::completeOperation(AtmState& state, OperationKind kind,
                                              const AccountId& accountId, Money amount, CashBreakdown cash) {
    if (state.lastOperationId == std::numeric_limits<std::uint64_t>::max()) {
        return AtmError::InvalidOperation;
    }
    OperationRecord record{state.lastOperationId + 1, kind, accountId, amount, std::move(cash)};
    if (!applyOperation(state, record)) {
        return AtmError::InvalidOperation;
    }
    if (!store_.commit(record)) {
        return AtmError::StorageFailure;
    }
    return record;
}

} // namespace bankomatix
