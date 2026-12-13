#include "bankomatix/journal_state_store.h"

#include "atomic_file.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace bankomatix {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view initialHeader = "ATM_INITIAL 1";
constexpr std::string_view journalHeader = "ATM_OPERATIONS 1";
// initial atm-data:
//  ACCOUNT: card-number, password, cash
//  CASH: banknote denominations, count
constexpr char defaultInitial[] = R"(ATM_INITIAL 1
ACCOUNT 1001 0123 5000
ACCOUNT 1002 4321 2000
CASH 1 20
CASH 2 20
CASH 5 20
CASH 10 20
CASH 200 3
CASH 500 1
END
)";

enum class ReadFailure {
    Missing,
    IO
};
using TextResult = std::variant<std::string, ReadFailure>;

struct LoadedJournal {
    AtmState state;
    std::string text;
};

TextResult readText(const fs::path& path) {
    std::error_code error;
    const fs::file_status status = fs::status(path, error);
    if (status.type() == fs::file_type::not_found) {
        return ReadFailure::Missing;
    }
    if (error || !fs::is_regular_file(status)) {
        return ReadFailure::IO;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return ReadFailure::IO;
    }
    std::string contents;
    char buffer[4096];
    while (input.read(buffer, sizeof buffer)) {
        contents.append(buffer, sizeof buffer);
    }
    contents.append(buffer, static_cast<std::size_t>(input.gcount()));
    if (input.bad() || !input.eof()) {
        return ReadFailure::IO;
    }
    return contents;
}

bool readHeader(std::istream& input, std::string_view expected) {
    std::string header;
    if (!std::getline(input, header)) {
        return false;
    }
    if (!header.empty() && header.back() == '\r') {
        header.pop_back();
    }
    return header == expected;
}

template<typename Number>
bool parseNumber(std::string_view text, Number& value) {
    if (text.empty()) {
        return false;
    }
    const char* end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool isDigits(const std::string& value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](char character) {
        return character >= '0' && character <= '9';
    });
}

bool insertCash(CashBreakdown& cash, std::string_view valueText, std::string_view countText) {
    Money value = 0;
    Quantity count = 0;
    if (!parseNumber(valueText, value) || !parseNumber(countText, count) || count < 0) {
        return false;
    }
    const std::optional<Denomination> denomination = denominationFromValue(value);
    return denomination && cash.emplace(*denomination, count).second;
}

bool parseInitial(const std::string& text, AtmState& state) {
    std::istringstream input(text);
    if (!readHeader(input, initialHeader)) {
        return false;
    }
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "END") {
            row >> std::ws;
            input >> std::ws;
            return row.eof() && input.eof() && !state.accounts.empty();
        }
        if (kind == "ACCOUNT") {
            AccountId id;
            Account account;
            std::string balanceText;
            if (!(row >> id >> account.pin >> balanceText)) {
                return false;
            }
            if (!isDigits(id) || account.pin.size() != 4 || !isDigits(account.pin)) {
                return false;
            }
            if (!parseNumber(balanceText, account.balance) || account.balance < 0) {
                return false;
            }
            if (!state.accounts.emplace(std::move(id), std::move(account)).second) {
                return false;
            }
        } else if (kind == "CASH") {
            std::string value;
            std::string count;
            if (!(row >> value >> count) || !insertCash(state.cash, value, count)) {
                return false;
            }
        } else {
            return false;
        }
        row >> std::ws;
        if (!row.eof()) {
            return false;
        }
    }
    return false;
}

bool parseBreakdown(std::string_view text, CashBreakdown& cash) {
    while (!text.empty()) {
        const std::size_t comma = text.find(',');
        const std::string_view entry = text.substr(0, comma);
        const std::size_t equals = entry.find('=');
        if (equals == std::string_view::npos || !insertCash(cash, entry.substr(0, equals), entry.substr(equals + 1))) {
            return false;
        }
        if (comma == std::string_view::npos) {
            return true;
        }
        text.remove_prefix(comma + 1);
    }
    return false;
}

bool replayJournal(const std::string& text, AtmState& state) {
    std::istringstream input(text);
    if (text.empty() || text.back() != '\n' || !readHeader(input, journalHeader)) {
        return false;
    }
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        OperationRecord record{};
        std::string id;
        std::string kind;
        std::string amount;
        std::string cash;
        if (!(row >> id >> kind >> record.accountId >> amount >> cash) || !parseNumber(id, record.id) ||
            !parseNumber(amount, record.amount) || !parseBreakdown(cash, record.cash)) {
            return false;
        }
        if (kind == "DEPOSIT") {
            record.kind = OperationKind::Deposit;
        } else if (kind == "WITHDRAW") {
            record.kind = OperationKind::Withdraw;
        } else {
            return false;
        }
        row >> std::ws;
        if (!row.eof() || !applyOperation(state, record)) {
            return false;
        }
    }
    return true;
}

std::variant<LoadedJournal, LoadError> readJournal(const fs::path& initialPath, const fs::path& journalPath) {
    const TextResult initial = readText(initialPath);
    if (const ReadFailure* failure = std::get_if<ReadFailure>(&initial)) {
        return *failure == ReadFailure::Missing ? LoadError::MissingInitialState : LoadError::IoError;
    }
    LoadedJournal loaded;
    if (!parseInitial(std::get<std::string>(initial), loaded.state)) {
        return LoadError::InvalidFormat;
    }

    TextResult journal = readText(journalPath);
    if (const ReadFailure* failure = std::get_if<ReadFailure>(&journal)) {
        if (*failure == ReadFailure::IO) {
            return LoadError::IoError;
        }
        loaded.text = std::string(journalHeader) + '\n';
        return loaded;
    }
    loaded.text = std::move(std::get<std::string>(journal));
    if (!replayJournal(loaded.text, loaded.state)) {
        return LoadError::InvalidFormat;
    }
    return loaded;
}

void appendRecord(std::string& journal, const OperationRecord& record) {
    journal += std::to_string(record.id);
    journal += record.kind == OperationKind::Deposit ? " DEPOSIT " : " WITHDRAW ";
    journal += record.accountId + ' ' + std::to_string(record.amount);
    char separator = ' ';
    for (const auto& [denomination, count] : record.cash) {
        if (count == 0) {
            continue;
        }
        journal += separator;
        journal += std::to_string(static_cast<Money>(denomination)) + '=' + std::to_string(count);
        separator = ',';
    }
    journal += '\n';
}

} // namespace

JournalStateStore::JournalStateStore(std::filesystem::path initialPath, std::filesystem::path journalPath) noexcept
    : initialPath_(std::move(initialPath)), journalPath_(std::move(journalPath)) {}

bool JournalStateStore::initialize(const fs::path& previousInitialPath) const {
    const TextResult current = readText(initialPath_);
    const ReadFailure* failure = std::get_if<ReadFailure>(&current);
    if (failure == nullptr) {
        return true;
    }
    if (*failure == ReadFailure::IO) {
        return false;
    }

    if (!previousInitialPath.empty()) {
        const TextResult previous = readText(previousInitialPath);
        if (const std::string* text = std::get_if<std::string>(&previous)) {
            AtmState state;
            return parseInitial(*text, state) && replaceFileAtomically(initialPath_, *text);
        }
        if (std::get<ReadFailure>(previous) == ReadFailure::IO) {
            return false;
        }
    }
    return replaceFileAtomically(initialPath_, defaultInitial);
}

LoadResult JournalStateStore::load() const {
    std::variant<LoadedJournal, LoadError> result = readJournal(initialPath_, journalPath_);
    if (LoadedJournal* loaded = std::get_if<LoadedJournal>(&result)) {
        return std::move(loaded->state);
    }
    return std::get<LoadError>(result);
}

bool JournalStateStore::commit(const OperationRecord& record) {
    std::variant<LoadedJournal, LoadError> result = readJournal(initialPath_, journalPath_);
    LoadedJournal* loaded = std::get_if<LoadedJournal>(&result);
    if (loaded == nullptr || !applyOperation(loaded->state, record)) {
        return false;
    }
    appendRecord(loaded->text, record);
    return replaceFileAtomically(journalPath_, loaded->text);
}

} // namespace bankomatix
