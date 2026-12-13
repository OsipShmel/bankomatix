#include "atm_window.h"
#include "bankomatix/journal_state_store.h"

#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>

#include <filesystem>

int main(int argc, char** argv) {
    QApplication app{argc, argv};
    QApplication::setApplicationName(QStringLiteral("Bankomatix"));

    const QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataPath.isEmpty() || !QDir().mkpath(dataPath)) {
        QMessageBox::critical(nullptr, QStringLiteral("Bankomatix"),
                              QStringLiteral("Не удалось создать папку данных банкомата."));
        return 1;
    }

    QLockFile lock{QDir(dataPath).filePath(QStringLiteral("atm.lock"))};
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        QMessageBox::critical(nullptr, QStringLiteral("Bankomatix"),
                              lock.error() == QLockFile::LockFailedError
                                  ? QStringLiteral("Банкомат уже запущен.")
                                  : QStringLiteral("Не удалось заблокировать журнал операций."));
        return 1;
    }

    const std::filesystem::path dataDirectory{dataPath.toStdU16String()};
    const std::filesystem::path executableDirectory{app.applicationDirPath().toStdU16String()};
    bankomatix::JournalStateStore store{dataDirectory / "atm-initial.txt", dataDirectory / "atm-journal.txt"};
    if (!store.initialize(executableDirectory / "atm-initial.txt")) {
        QMessageBox::critical(nullptr, QStringLiteral("Bankomatix"),
                              QStringLiteral("Не удалось подготовить начальные данные банкомата."));
        return 1;
    }
    bankomatix::AtmService service{store};
    bankomatix::AtmWindow window{service, store};
    window.show();
    return app.exec();
}
