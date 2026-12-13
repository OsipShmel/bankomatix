#ifndef BANKOMATIX_JOURNAL_STATE_STORE_H
#define BANKOMATIX_JOURNAL_STATE_STORE_H

#include "bankomatix/state_store.h"

#include <filesystem>

namespace bankomatix {

/// Replays committed operations over fixed opening balances and stock.
class JournalStateStore final : public IStateStore {
public:
    JournalStateStore(std::filesystem::path initialPath, std::filesystem::path journalPath) noexcept;

    // Creates the initial file under the caller's writer lock.
    [[nodiscard]] bool initialize(const std::filesystem::path& previousInitialPath = {}) const;
    [[nodiscard]] LoadResult load() const override;
    [[nodiscard]] bool commit(const OperationRecord& record) override;

private:
    std::filesystem::path initialPath_;
    std::filesystem::path journalPath_;
};

} // namespace bankomatix

#endif
