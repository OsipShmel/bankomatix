#ifndef BANKOMATIX_ATM_WINDOW_H
#define BANKOMATIX_ATM_WINDOW_H

#include "bankomatix/atm_service.h"

#include <QWidget>

class QKeyEvent;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

namespace bankomatix {

/// Owns the current screen and session. The service executes all account commands.
class AtmWindow final : public QWidget {
public:
    AtmWindow(AtmService& service, const IStateStore& store);

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    enum class Page { Login, Menu, Withdraw, Deposit, Confirm, Receipt };

    void render();
    void renderLogin(QVBoxLayout& left, QVBoxLayout& right);
    void renderMenu(QVBoxLayout& left, QVBoxLayout& right);
    void renderWithdraw(QVBoxLayout& left, QVBoxLayout& right);
    void renderDeposit(QVBoxLayout& left, QVBoxLayout& right);
    void renderSummary(QVBoxLayout& left, QVBoxLayout& right);
    void addKeypad(QVBoxLayout& layout);
    void changeDeposit(Denomination denomination, Quantity delta);
    void enterDigit(const QString& digit);
    void startOperation(OperationKind kind);
    void back();
    void exitSession();
    void next();

    AtmService& service_;
    const IStateStore& store_;
    AccountId selected_;
    AccountId account_;
    std::map<AccountId, Account> cards_;
    CashBreakdown stock_;
    CashBreakdown cash_;
    std::optional<OperationRecord> receipt_;
    Money balance_ = 0;
    OperationKind operation_ = OperationKind::Withdraw;
    Page page_ = Page::Login;
    Page renderedPage_ = Page::Login;
    QString input_;
    QString error_;
    QVBoxLayout* screenLayout_;
    QScrollArea* screen_ = nullptr;
};

} // namespace bankomatix

#endif
