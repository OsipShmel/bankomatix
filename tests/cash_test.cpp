#include "bankomatix/cash.h"

#include <gtest/gtest.h>
#include <limits>

namespace bankomatix {
namespace {

TEST(WithdrawalPlan, FindsAnExactCombinationWhenGreedyWouldFail) {
    const CashBreakdown available{{Denomination::Rub500, 1}, {Denomination::Rub200, 3}};
    const CashBreakdown expected{{Denomination::Rub200, 3}};
    EXPECT_EQ(planWithdrawal(600, available), expected);
}

TEST(WithdrawalPlan, UsesCoinsForTheRemainder) {
    const CashBreakdown available{{Denomination::Rub500, 1}, {Denomination::Rub10, 3}};
    const CashBreakdown expected{{Denomination::Rub500, 1}, {Denomination::Rub10, 2}};
    EXPECT_EQ(planWithdrawal(520, available), expected);
}

TEST(WithdrawalPlan, PrefersBanknotesEvenWhenTheyRequireMorePieces) {
    const CashBreakdown available{
        {Denomination::Rub5000, 1}, {Denomination::Rub500, 1},
        {Denomination::Rub200, 23}, {Denomination::Rub10, 10}
    };
    const CashBreakdown expected{{Denomination::Rub500, 1}, {Denomination::Rub200, 23}};
    EXPECT_EQ(planWithdrawal(5100, available), expected);
}

TEST(WithdrawalPlan, MinimizesPiecesWhenTheCoinCountIsEqual) {
    const CashBreakdown available{
        {Denomination::Rub500, 1}, {Denomination::Rub200, 3}, {Denomination::Rub100, 1}
    };
    const CashBreakdown expected{{Denomination::Rub500, 1}, {Denomination::Rub100, 1}};
    EXPECT_EQ(planWithdrawal(600, available), expected);
}

TEST(WithdrawalPlan, RespectsTheCountOfEachDenomination) {
    const CashBreakdown available{{Denomination::Rub500, 1}, {Denomination::Rub200, 2}};
    EXPECT_EQ(planWithdrawal(600, available), std::nullopt);
}

TEST(CashTotal, AddsBanknotesAndCoins) {
    EXPECT_EQ(cashTotal({{Denomination::Rub200, 3}, {Denomination::Rub10, 1}}), 610);
}

TEST(CashTotal, RejectsInvalidQuantitiesAndOverflow) {
    EXPECT_EQ(cashTotal({{Denomination::Rub10, -1}}), std::nullopt);
    EXPECT_EQ(cashTotal({{Denomination::Rub10, std::numeric_limits<Money>::max()}}), std::nullopt);
}

} // namespace
} // namespace bankomatix
