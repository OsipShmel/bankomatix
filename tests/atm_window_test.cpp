#include "atm_window.h"
#include "bankomatix/journal_state_store.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

namespace bankomatix {
namespace {

void press(AtmWindow& window, const QString& name) {
    QPushButton* button = nullptr;
    const QList<QPushButton*> buttons = window.findChildren<QPushButton*>(name);
    for (QList<QPushButton*>::const_iterator it = buttons.cbegin(); it != buttons.cend(); ++it) {
        if ((*it)->isVisibleTo(&window)) {
            button = *it;
            break;
        }
    }
    ASSERT_NE(button, nullptr) << name.toStdString();
    ASSERT_TRUE(button->isEnabled());
    button->click();
    QApplication::processEvents();
}

bool hasText(const AtmWindow& window, const QString& text) {
    const QList<QLabel*> labels = window.findChildren<QLabel*>();
    for (QList<QLabel*>::const_iterator it = labels.cbegin(); it != labels.cend(); ++it) {
        if ((*it)->isVisibleTo(&window) && (*it)->text().contains(text)) {
            return true;
        }
    }
    return false;
}

TEST(AtmWindowTest, ShowsAndCommitsMixedCashThroughTheWindow) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const std::filesystem::path root{directory.path().toStdU16String()};
    const std::filesystem::path initial = root / "initial.txt";
    std::ofstream{initial} << "ATM_INITIAL 1\nACCOUNT 1001 0123 5000\nCASH 500 1\nEND\n";
    JournalStateStore store{initial, root / "journal.txt"};
    AtmService service{store};
    AtmWindow window{service, store};
    window.show();
    QApplication::processEvents();

    ASSERT_TRUE(hasText(window, QStringLiteral("ПИН карты · 0123")));
    for (const QString& name : {QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"),
                                QStringLiteral("3"), QStringLiteral("next"),
                                QStringLiteral("deposit"), QStringLiteral("plus10"),
                                QStringLiteral("plus10"), QStringLiteral("plus5"),
                                QStringLiteral("next"), QStringLiteral("next"),
                                QStringLiteral("back"), QStringLiteral("withdraw"),
                                QStringLiteral("5"), QStringLiteral("2"),
                                QStringLiteral("5"), QStringLiteral("next")}) {
        ASSERT_NO_FATAL_FAILURE(press(window, name));
    }
    EXPECT_TRUE(hasText(window, QStringLiteral("К выдаче")));
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{5025}});
    ASSERT_NO_FATAL_FAILURE(press(window, QStringLiteral("next")));
    EXPECT_TRUE(hasText(window, QStringLiteral("Заберите наличные")));
    EXPECT_TRUE(hasText(window, QStringLiteral("Купюра · × 1")));
    EXPECT_TRUE(hasText(window, QStringLiteral("Монета · × 2")));
    EXPECT_EQ(service.balance("1001"), BalanceResult{Money{4500}});
    EXPECT_EQ(std::get<AtmState>(store.load()).lastOperationId, 2);
}

} // namespace
} // namespace bankomatix

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    QApplication application{argc, argv};
    return RUN_ALL_TESTS();
}
