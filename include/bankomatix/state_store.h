#ifndef BANKOMATIX_STATE_STORE_H
#define BANKOMATIX_STATE_STORE_H

#include "bankomatix/atm_state.h"

#include <variant>

namespace bankomatix {

enum class LoadError { MissingInitialState, InvalidFormat, IoError };
using LoadResult = std::variant<AtmState, LoadError>;

/// Storage interface used by AtmService to read ATM data and save deposits and withdrawals.
class IStateStore {
public:
    virtual ~IStateStore() noexcept = default;

    /// Returns the accounts, cash inventory and last operation ID, or a load error.
    [[nodiscard]] virtual LoadResult load() const = 0;

    /// Applies the next operation to stored state. On failure, returns false and keeps the previous state.
    [[nodiscard]] virtual bool commit(const OperationRecord& record) = 0;
    // I hope i used nodiscard correctly.
};

} // namespace bankomatix

#endif
