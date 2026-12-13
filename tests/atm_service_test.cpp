#include "bankomatix/atm_service.h"

#include <gtest/gtest.h>
#include <limits>
#include <utility>

namespace bankomatix {
namespace {

class InMemoryStateStore final : public IStateStore {
public:
    explicit InMemoryStateStore(AtmState initialState) : state(std::move(initialState)) {}

    LoadResult load() const override {
        return state;
    }

    bool commit(const OperationRecord& record) override {
        return !rejectWrites && applyOperation(state, record);
    }

    AtmState state;
    bool rejectWrites = false;
};

AtmState initialState() {
    return {{{"1001", {"0123", 5000}}, {"1002", {"4321", 2000}}}, {{Denomination::Rub200, 3}}, 0};
}

TEST(AtmServiceTest, ChecksPinAsTextAndReadsTheAccountBalance) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    EXPECT_EQ(service.login("1001", "0123"), LoginResult{AccountId{"1001"}});
    EXPECT_EQ(service.login("1001", "123"), LoginResult{AtmError::InvalidCredentials});
    EXPECT_EQ(service.login("9999", "0123"), LoginResult{AtmError::InvalidCredentials});
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{5000}});
}

TEST(AtmServiceTest, CommitsOneWithdrawalWithTheExactPayout) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};

    const OperationResult result = service.withdraw("1001", 600);
    const OperationRecord* record = std::get_if<OperationRecord>(&result);
    ASSERT_NE(record, nullptr);
    const CashBreakdown expected{{Denomination::Rub200, 3}};
    EXPECT_EQ(record->id, 1);
    EXPECT_EQ(record->kind, OperationKind::Withdraw);
    EXPECT_EQ(record->accountId, "1001");
    EXPECT_EQ(record->amount, 600);
    EXPECT_EQ(record->cash, expected);
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{4400}});
    EXPECT_TRUE(store.state.cash.empty());
    EXPECT_EQ(store.state.lastOperationId, 1);
}

TEST(AtmServiceTest, MakesDepositedCashAvailableToAnotherAccount) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    const CashBreakdown deposited{{Denomination::Rub500, 1}, {Denomination::Rub10, 1}};
    const OperationResult deposit = service.deposit("1002", deposited);
    ASSERT_TRUE(std::holds_alternative<OperationRecord>(deposit));
    EXPECT_EQ(service.balance("1002"), BalanceResult{Money{2510}});

    const OperationResult withdrawal = service.withdraw("1001", 510);
    const OperationRecord* record = std::get_if<OperationRecord>(&withdrawal);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->cash, deposited);
    EXPECT_EQ(record->id, 2);
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{4490}});
}

TEST(AtmServiceTest, OmitsUnusedDenominationsFromTheDepositReceipt) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    const CashBreakdown input{{Denomination::Rub10, 0}, {Denomination::Rub100, 2}};
    const CashBreakdown expected{{Denomination::Rub100, 2}};
    const OperationResult result = service.deposit("1001", input);
    const OperationRecord* record = std::get_if<OperationRecord>(&result);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->cash, expected);
    EXPECT_EQ(record->amount, 200);
}

TEST(AtmServiceTest, DistinguishesBalanceAndCashFailures) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    EXPECT_EQ(std::get<AtmError>(service.withdraw("1002", 2500)), AtmError::InsufficientFunds);
    EXPECT_EQ(std::get<AtmError>(service.withdraw("1002", 550)), AtmError::CannotDispenseExactAmount);
    EXPECT_EQ(store.state.lastOperationId, 0);
}

TEST(AtmServiceTest, PreviewsThePayoutWithoutCommitting) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    store.state.cash.emplace(Denomination::Rub5, 1);
    const CashBreakdown expected{{Denomination::Rub200, 1}, {Denomination::Rub5, 1}};

    EXPECT_EQ(service.previewWithdrawal("1001", 205), WithdrawalPreview{expected});
    EXPECT_EQ(service.previewWithdrawal("1001", 201),
              WithdrawalPreview{AtmError::CannotDispenseExactAmount});
    EXPECT_EQ(service.previewWithdrawal("1002", 2500), WithdrawalPreview{AtmError::InsufficientFunds});
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{5000}});
    EXPECT_EQ(store.state.lastOperationId, 0);
}

TEST(AtmServiceTest, RejectsInvalidAmountsAndMissingAccounts) {
    InMemoryStateStore store{initialState()};
    AtmService service{store};
    EXPECT_EQ(std::get<AtmError>(service.withdraw("1001", 0)), AtmError::InvalidAmount);
    EXPECT_EQ(std::get<AtmError>(service.withdraw("1001", 50'001)), AtmError::InvalidAmount);
    EXPECT_EQ(std::get<AtmError>(service.deposit("1001", {{Denomination::Rub10, -1}})), AtmError::InvalidAmount);
    EXPECT_EQ(std::get<AtmError>(service.deposit("9999", {{Denomination::Rub10, 1}})), AtmError::UnknownAccount);
    EXPECT_EQ(store.state.lastOperationId, 0);
}

TEST(AtmServiceTest, LeavesTheBalanceAndStockIntactWhenTheCommitFails) {
    InMemoryStateStore store{initialState()};
    store.rejectWrites = true;
    AtmService service{store};
    EXPECT_EQ(std::get<AtmError>(service.withdraw("1001", 600)), AtmError::StorageFailure);
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{5000}});
    EXPECT_EQ(store.state.cash.at(Denomination::Rub200), 3);
    EXPECT_EQ(store.state.lastOperationId, 0);
}

TEST(ApplyOperation, RejectsBalanceOverflowBeforeChangingTheCash) {
    AtmState state = initialState();
    state.accounts.at("1001").balance = std::numeric_limits<Money>::max();
    const OperationRecord record{1, OperationKind::Deposit, "1001", 10, {{Denomination::Rub10, 1}}};
    EXPECT_FALSE(applyOperation(state, record));
    EXPECT_EQ(state.cash.count(Denomination::Rub10), 0);
    EXPECT_EQ(state.accounts.at("1001").balance, std::numeric_limits<Money>::max());
    EXPECT_EQ(state.lastOperationId, 0);
}

} // namespace
} // namespace bankomatix
