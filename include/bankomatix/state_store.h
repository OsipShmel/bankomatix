#ifndef BANKOMATIX_STATE_STORE_H
#define BANKOMATIX_STATE_STORE_H

#include "bankomatix/atm_state.h"

#include <variant>

namespace bankomatix {

enum class LoadError { MissingInitialState, InvalidFormat, IoError };
using LoadResult = std::variant<AtmState, LoadError>;

// Supplies the current state and commits one numbered operation at a time.
class IStateStore {
public:
    virtual ~IStateStore() noexcept = default;
    [[nodiscard]] virtual LoadResult load() const = 0;
    [[nodiscard]] virtual bool commit(const OperationRecord& record) = 0;
};

} // namespace bankomatix

#endif
