#include "bankomatix/atm_service.h"
#include "bankomatix/journal_state_store.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <system_error>

namespace bankomatix {
namespace {

namespace fs = std::filesystem;

bool writeText(const fs::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    return static_cast<bool>(file);
}

std::string readText(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

class JournalStoreTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::error_code error;
        const fs::path root = fs::temp_directory_path(error);
        ASSERT_FALSE(error);
        for (int attempt = 0; attempt < 256; ++attempt) {
            const fs::path candidate = root / ("bankomatix-test-" + std::to_string(attempt));
            if (fs::create_directory(candidate, error)) {
                directory_ = candidate;
                break;
            }
            ASSERT_FALSE(error);
        }
        ASSERT_FALSE(directory_.empty());
        initial_ = directory_ / "atm-initial.txt";
        journal_ = directory_ / "atm-operations.log";
        ASSERT_TRUE(writeText(initial_, "ATM_INITIAL 1\nACCOUNT 1001 0123 5000\nACCOUNT 1002 4321 2000\n"
                                        "CASH 500 1\nCASH 200 3\nEND\n"));
    }

    void TearDown() override {
        if (!directory_.empty()) {
            std::error_code error;
            fs::remove_all(directory_, error);
        }
    }

    fs::path directory_;
    fs::path initial_;
    fs::path journal_;
};

TEST_F(JournalStoreTest, LoadsOpeningBalancesAndStockWithoutAJournal) {
    JournalStateStore store{initial_, journal_};
    const LoadResult loaded = store.load();
    const AtmState* state = std::get_if<AtmState>(&loaded);
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(state->accounts.at("1001").balance, 5000);
    EXPECT_EQ(state->cash.at(Denomination::Rub200), 3);
    EXPECT_EQ(state->lastOperationId, 0);
    EXPECT_FALSE(fs::exists(journal_));
}

TEST_F(JournalStoreTest, CreatesTheDefaultCashAndReplaysTheJournalIfTheInitialFileIsLost) {
    ASSERT_TRUE(fs::remove(initial_));
    JournalStateStore store{initial_, journal_};
    ASSERT_TRUE(store.initialize());
    EXPECT_TRUE(fs::is_regular_file(initial_));
    EXPECT_FALSE(fs::exists(journal_));

    AtmService service{store};
    EXPECT_EQ(service.login("1001", "0123"), LoginResult{AccountId{"1001"}});
    const CashBreakdown expected{{Denomination::Rub500, 1}, {Denomination::Rub10, 2}, {Denomination::Rub5, 1}};
    EXPECT_EQ(service.previewWithdrawal("1001", 525), WithdrawalPreview{expected});
    ASSERT_TRUE(std::holds_alternative<OperationRecord>(service.withdraw("1001", 525)));

    const std::string journal = readText(journal_);
    ASSERT_TRUE(fs::remove(initial_));
    ASSERT_TRUE(store.initialize());
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{4475}});
    EXPECT_EQ(readText(journal_), journal);
}

TEST_F(JournalStoreTest, ImportsPreviousInitialDataOnlyWhenTheCurrentFileIsMissing) {
    const fs::path previous = directory_ / "previous-initial.txt";
    const std::string first = "ATM_INITIAL 1\nACCOUNT 1001 0123 9000\nCASH 200 3\nEND\n";
    const std::string second = "ATM_INITIAL 1\nACCOUNT 1001 0123 8000\nCASH 200 3\nEND\n";
    ASSERT_TRUE(writeText(previous, first));
    ASSERT_TRUE(fs::remove(initial_));
    ASSERT_TRUE(writeText(journal_, "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n"));

    JournalStateStore store{initial_, journal_};
    ASSERT_TRUE(store.initialize(previous));
    EXPECT_EQ(readText(initial_), first);
    EXPECT_EQ(AtmService{store}.balance("1001"), BalanceResult{Money{8400}});
    ASSERT_TRUE(writeText(previous, second));
    ASSERT_TRUE(store.initialize(previous));
    EXPECT_EQ(readText(initial_), first);
}

TEST_F(JournalStoreTest, ReopensBothAccountsAndCashAfterTwoRealCommits) {
    JournalStateStore store{initial_, journal_};
    AtmService service{store};
    ASSERT_TRUE(std::holds_alternative<OperationRecord>(service.withdraw("1001", 600)));
    ASSERT_TRUE(std::holds_alternative<OperationRecord>(service.deposit("1002", {
        {Denomination::Rub500, 1}, {Denomination::Rub10, 1}
    })));
    EXPECT_EQ(readText(journal_), "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n2 DEPOSIT 1002 510 10=1,500=1\n");

    const JournalStateStore reopened{initial_, journal_};
    const LoadResult loaded = reopened.load();
    const AtmState* state = std::get_if<AtmState>(&loaded);
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(state->accounts.at("1001").balance, 4400);
    EXPECT_EQ(state->accounts.at("1002").balance, 2510);
    EXPECT_EQ(state->cash.at(Denomination::Rub500), 2);
    EXPECT_EQ(state->cash.at(Denomination::Rub10), 1);
    EXPECT_EQ(state->cash.count(Denomination::Rub200), 0);
    EXPECT_EQ(state->lastOperationId, 2);
}

TEST_F(JournalStoreTest, RejectsOperationNumbersWithAGap) {
    ASSERT_TRUE(writeText(journal_, "ATM_OPERATIONS 1\n2 WITHDRAW 1001 600 200=3\n"));
    const JournalStateStore store{initial_, journal_};
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::InvalidFormat);
}

TEST_F(JournalStoreTest, RejectsARecordWhoseBreakdownDoesNotMatchTheAmount) {
    ASSERT_TRUE(writeText(journal_, "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=2\n"));
    const JournalStateStore store{initial_, journal_};
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::InvalidFormat);
}

TEST_F(JournalStoreTest, RejectsAnIncompletePublishedRecord) {
    ASSERT_TRUE(writeText(journal_, "ATM_OPERATIONS 1\n1 DEPOSIT 1001 100 100="));
    const JournalStateStore store{initial_, journal_};
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::InvalidFormat);
}

TEST_F(JournalStoreTest, IgnoresStagingLeftByAnInterruptedCommit) {
    ASSERT_TRUE(writeText(journal_, "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n"));
    const fs::path stagedDirectory = directory_ / "atm-operations.log.tmp.0";
    ASSERT_TRUE(fs::create_directory(stagedDirectory));
    ASSERT_TRUE(writeText(stagedDirectory / "pending", "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n"
                                                       "2 DEPOSIT 1001 500 500=1\n"));

    JournalStateStore store{initial_, journal_};
    AtmService service{store};
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{4400}});
    ASSERT_TRUE(std::holds_alternative<OperationRecord>(service.deposit("1002", {{Denomination::Rub10, 1}})));
    EXPECT_EQ(readText(journal_), "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n2 DEPOSIT 1002 10 10=1\n");
}

TEST_F(JournalStoreTest, RejectsAConflictingCommitWithoutChangingThePublishedJournal) {
    const std::string published = "ATM_OPERATIONS 1\n1 WITHDRAW 1001 600 200=3\n";
    ASSERT_TRUE(writeText(journal_, published));
    JournalStateStore store{initial_, journal_};
    const OperationRecord stale{1, OperationKind::Deposit, "1001", 10, {{Denomination::Rub10, 1}}};
    EXPECT_FALSE(store.commit(stale));
    EXPECT_EQ(readText(journal_), published);
}

TEST_F(JournalStoreTest, DetectsInvalidOrMissingInitialData) {
    const JournalStateStore store{initial_, journal_};
    ASSERT_TRUE(writeText(initial_, "ATM_INITIAL 1\nACCOUNT 1001 0123 5000\nCASH 20 1\nEND\n"));
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::InvalidFormat);
    ASSERT_TRUE(fs::remove(initial_));
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::MissingInitialState);
}

TEST_F(JournalStoreTest, ReportsIoErrorWhenADataPathIsADirectory) {
    const JournalStateStore store{initial_, journal_};
    ASSERT_TRUE(fs::create_directory(journal_));
    EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::IoError);

    ASSERT_TRUE(fs::remove(initial_));
    ASSERT_TRUE(fs::create_directory(initial_));
    EXPECT_FALSE(store.initialize());
    EXPECT_TRUE(fs::is_directory(initial_));
}

TEST_F(JournalStoreTest, RejectsMalformedAndDuplicateAccountRows) {
    const JournalStateStore store{initial_, journal_};
    for (const char* row : {"ACCOUNT 1002 4321", "ACCOUNT abc 1234 0", "ACCOUNT 1002 12a4 0",
                            "ACCOUNT 1002 123 0", "ACCOUNT 1002 1234 50x", "ACCOUNT 1002 1234 -1",
                            "ACCOUNT 1001 1111 100", "ACCOUNT 1002 1234 0 extra"}) {
        SCOPED_TRACE(row);
        ASSERT_TRUE(writeText(initial_, std::string{"ATM_INITIAL 1\nACCOUNT 1001 0123 5000\n"} + row + "\nEND\n"));
        EXPECT_EQ(std::get<LoadError>(store.load()), LoadError::InvalidFormat);
    }
}

} // namespace
} // namespace bankomatix
