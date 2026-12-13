#include "atm_window.h"

#include <QApplication>
#include <QFrame>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <functional>
#include <limits>
#include <utility>

namespace bankomatix {
namespace {

QString money(Money amount) {
    return QLocale(QLocale::Russian, QLocale::Russia).toString(static_cast<qlonglong>(amount))
        + QStringLiteral(" ₽");
}

QString number(Quantity count) {
    return QString::number(static_cast<qlonglong>(count));
}

QString cardNumber(const AccountId& id) {
    return QStringLiteral("•• ") + QString::fromStdString(id);
}

QString message(AtmError error) {
    switch (error) {
    case AtmError::InvalidCredentials: return QStringLiteral("Неверный ПИН-код.");
    case AtmError::UnknownAccount: return QStringLiteral("Карта недоступна.");
    case AtmError::InvalidAmount: return QStringLiteral("Введите сумму от 1 до 50 000 ₽.");
    case AtmError::InsufficientFunds: return QStringLiteral("Недостаточно средств на карте.");
    case AtmError::CannotDispenseExactAmount: return QStringLiteral("Нет подходящих номиналов для этой суммы.");
    case AtmError::InvalidOperation: return QStringLiteral("Операцию выполнить невозможно.");
    case AtmError::StorageFailure: return QStringLiteral("Ошибка доступа к данным банкомата.");
    }
    return {};
}

QLabel* label(QBoxLayout& layout, const QString& text, const char* style = "hint") {
    QLabel* widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setObjectName(QString::fromLatin1(style));
    widget->setWordWrap(true);
    layout.addWidget(widget);
    return widget;
}

QPushButton* button(const QString& text, const QString& name, const QObject& context,
                    const std::function<void()>& action, const char* style = "") {
    QPushButton* widget = new QPushButton(text);
    widget->setObjectName(name);
    widget->setProperty("style", QString::fromLatin1(style));
    widget->setCursor(Qt::PointingHandCursor);
    QObject::connect(widget, &QPushButton::clicked, &context, action);
    return widget;
}

void card(QVBoxLayout& layout, const AccountId& id, bool alternate) {
    QFrame* frame = new QFrame;
    frame->setObjectName(alternate ? QStringLiteral("cardAlt") : QStringLiteral("card"));
    frame->setMinimumHeight(190);
    QVBoxLayout* body = new QVBoxLayout(frame);
    body->setContentsMargins(25, 23, 25, 23);
    label(*body, QStringLiteral("Bankomatix"), "cardTitle");
    label(*body, QStringLiteral("▤"), "chip");
    body->addStretch();
    label(*body, QStringLiteral("••••  ••••  ••••  ") + QString::fromStdString(id), "cardNumber");
    layout.addWidget(frame);
}

void cashTray(QVBoxLayout& layout, const CashBreakdown& cash) {
    QGridLayout* grid = new QGridLayout;
    grid->setSpacing(10);
    int position = 0;
    for (CashBreakdown::const_reverse_iterator it = cash.crbegin(); it != cash.crend(); ++it) {
        const bool coin = static_cast<Money>(it->first) < 50;
        QFrame* tile = new QFrame;
        tile->setObjectName(QStringLiteral("cashPiece"));
        QVBoxLayout* contents = new QVBoxLayout(tile);
        QLabel* token = label(*contents, money(static_cast<Money>(it->first)), coin ? "coin" : "bill");
        token->setAlignment(Qt::AlignCenter);
        if (coin) {
            token->setFixedSize(58, 58);
        } else {
            token->setFixedHeight(40);
        }
        contents->setAlignment(token, Qt::AlignHCenter);
        QLabel* count = label(*contents, (coin ? QStringLiteral("Монета") : QStringLiteral("Купюра"))
                              + QStringLiteral(" · × ") + number(it->second));
        count->setAlignment(Qt::AlignCenter);
        grid->addWidget(tile, position / 3, position % 3);
        ++position;
    }
    layout.addLayout(grid);
}

} // namespace

AtmWindow::AtmWindow(AtmService& service, const IStateStore& store)
    : service_(service), store_(store), screenLayout_(new QVBoxLayout(this)) {
    setWindowTitle(QStringLiteral("Bankomatix"));
    resize(1060, 760);
    setMinimumSize(720, 550);
    screenLayout_->setContentsMargins(0, 0, 0, 0);
    setStyleSheet(R"(
        AtmWindow, QScrollArea, QWidget#shell { background: #f1f4fa; }
        QScrollArea { border: 0; }
        QLabel { color: #131f39; font-size: 16px; }
        QLabel#brand { font-size: 27px; font-weight: bold; color: #2548da; }
        QLabel#heading { font-size: 37px; font-weight: bold; }
        QLabel#section { font-size: 24px; font-weight: bold; }
        QLabel#amount { font-size: 50px; font-weight: bold; }
        QLabel#hint { color: #50617b; }
        QLabel#error { color: #a71933; font-weight: bold; }
        QLabel#dots { color: #2548da; font-size: 27px; }
        QLabel#success { background: #daf7ea; color: #087654; border-radius: 32px; font-size: 34px; }
        QFrame#surface { background: white; border-radius: 30px; }
        QFrame#card { border-radius: 22px; background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #14266c,stop:1 #416ff2); }
        QFrame#cardAlt { border-radius: 22px; background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #09353f,stop:1 #15998d); }
        QLabel#cardTitle, QLabel#cardNumber { color: white; font-size: 22px; font-weight: bold; }
        QLabel#chip { color: #ffde8d; font-size: 28px; }
        QPushButton { border: 1px solid transparent; border-radius: 13px; padding: 8px 12px;
                      min-height: 28px; background: #eff3fa; color: #131f39; font-size: 16px; font-weight: bold; }
        QPushButton:hover { background: #e0e8ff; }
        QPushButton:focus { border-color: #2548da; }
        QPushButton[style="selected"] { border-color: #2548da; background: #eef3ff; color: #2548da; }
        QPushButton[style="link"] { background: transparent; color: #2548da; }
        QPushButton[style="key"] { min-height: 38px; font-size: 22px; }
        QPushButton[style="action"] { min-height: 68px; color: #2548da; font-size: 21px; }
        QPushButton[style="primary"] { min-height: 42px; background: #2548da; color: white; font-size: 19px; }
        QPushButton[style="primary"]:hover { background: #1835b9; }
        QPushButton[style="primary"]:focus { border: 2px solid #7994ff; }
        QPushButton:disabled { background: #e7ebf3; color: #74819a; }
        QFrame#cashPiece { background: #f8faf8; border: 1px solid #d6dcda; border-radius: 12px; }
        QLabel#bill { background: #d8ecdd; color: #21573f; border: 3px double #488567; border-radius: 5px; font-weight: bold; padding: 0 3px; }
        QLabel#coin { background: #efda96; color: #5a4317; border: 4px double #977732; border-radius: 29px; font-weight: bold; }
    )");
    const LoadResult initial = store_.load();
    if (const AtmState* state = std::get_if<AtmState>(&initial)) {
        cards_ = state->accounts;
        if (!cards_.empty()) {
            selected_ = cards_.cbegin()->first;
        }
    } else {
        error_ = message(AtmError::StorageFailure);
    }
    render();
}

void AtmWindow::render() {
    QString focusedButton;
    int scrollPosition = 0;
    if (screen_ != nullptr) {
        if (renderedPage_ == page_) {
            scrollPosition = screen_->verticalScrollBar()->value();
            QWidget* focused = QApplication::focusWidget();
            if (focused != nullptr && screen_->isAncestorOf(focused)) {
                focusedButton = focused->objectName();
            }
        }
        screenLayout_->removeWidget(screen_);
        screen_->hide();
        screen_->deleteLater();
    }
    QScrollArea* scroll = new QScrollArea(this);
    screen_ = scroll;
    QWidget* shell = new QWidget;
    shell->setObjectName(QStringLiteral("shell"));
    scroll->setWidget(shell);
    scroll->setWidgetResizable(true);
    QVBoxLayout* outer = new QVBoxLayout(shell);
    outer->setContentsMargins(34, 20, 34, 20);
    outer->setSpacing(13);
    QHBoxLayout* header = new QHBoxLayout;
    label(*header, QStringLiteral("Bankomatix"), "brand");
    header->addStretch();
    if (page_ != Page::Login && page_ != Page::Receipt) {
        header->addWidget(button(QStringLiteral("Завершить сеанс"), QStringLiteral("exit"),
                                 *this, [this] { exitSession(); }, "link"));
    }
    outer->addLayout(header);

    QFrame* surface = new QFrame;
    surface->setObjectName(QStringLiteral("surface"));
    QHBoxLayout* columns = new QHBoxLayout(surface);
    columns->setContentsMargins(40, 30, 40, 30);
    columns->setSpacing(48);
    QVBoxLayout* left = new QVBoxLayout;
    QVBoxLayout* right = new QVBoxLayout;
    left->setSpacing(13);
    right->setSpacing(12);
    left->setAlignment(Qt::AlignVCenter);
    right->setAlignment(Qt::AlignVCenter);
    columns->addLayout(left, 1);
    columns->addLayout(right, 1);
    outer->addWidget(surface, 1);

    switch (page_) {
    case Page::Login: renderLogin(*left, *right); break;
    case Page::Menu: renderMenu(*left, *right); break;
    case Page::Withdraw: renderWithdraw(*left, *right); break;
    case Page::Deposit: renderDeposit(*left, *right); break;
    case Page::Confirm:
    case Page::Receipt: renderSummary(*left, *right); break;
    }
    if (!error_.isEmpty()) {
        label(*right, error_, "error");
    }

    QHBoxLayout* footer = new QHBoxLayout;
    if (page_ == Page::Login) {
        const std::map<AccountId, Account>::const_iterator selected = cards_.find(selected_);
        if (selected != cards_.cend()) {
            label(*footer, QStringLiteral("ПИН карты · ") + QString::fromStdString(selected->second.pin));
        }
    } else if (page_ == Page::Menu) {
        label(*footer, QStringLiteral("Карта ") + cardNumber(account_));
    } else {
        footer->addWidget(button(page_ == Page::Receipt ? QStringLiteral("‹  В меню") : QStringLiteral("‹  Назад"),
                                 QStringLiteral("back"), *this, [this] { back(); }, "link"));
    }
    footer->addStretch();
    outer->addLayout(footer);
    screenLayout_->addWidget(screen_);
    screen_->show();
    screen_->verticalScrollBar()->setValue(scrollPosition);
    if (!focusedButton.isEmpty()) {
        QPushButton* focus = screen_->findChild<QPushButton*>(focusedButton);
        if (focus != nullptr && focus->isEnabled()) {
            focus->setFocus();
        }
    }
    renderedPage_ = page_;
}

void AtmWindow::renderLogin(QVBoxLayout& left, QVBoxLayout& right) {
    label(left, QStringLiteral("Выберите карту"), "heading");
    if (selected_.empty()) {
        label(left, QStringLiteral("Карты недоступны."));
        return;
    }
    card(left, selected_, selected_ != cards_.cbegin()->first);
    QGridLayout* choices = new QGridLayout;
    int position = 0;
    for (std::map<AccountId, Account>::const_iterator it = cards_.cbegin(); it != cards_.cend(); ++it) {
        const AccountId id = it->first;
        choices->addWidget(button(cardNumber(id), QStringLiteral("card") + QString::fromStdString(id),
                                  *this, [this, id] {
            selected_ = id;
            input_.clear();
            error_.clear();
            render();
        }, id == selected_ ? "selected" : ""), position / 2, position % 2);
        ++position;
    }
    left.addLayout(choices);
    label(right, QStringLiteral("Введите ПИН-код"), "section")->setAlignment(Qt::AlignCenter);
    QStringList dots;
    for (int i = 0; i < 4; ++i) {
        dots.append(i < input_.size() ? QStringLiteral("●") : QStringLiteral("○"));
    }
    label(right, dots.join(QStringLiteral("   ")), "dots")->setAlignment(Qt::AlignCenter);
    addKeypad(right);
    QPushButton* enter = button(QStringLiteral("Войти"), QStringLiteral("next"),
                                *this, [this] { next(); }, "primary");
    enter->setEnabled(input_.size() == 4);
    right.addWidget(enter);
}

void AtmWindow::renderMenu(QVBoxLayout& left, QVBoxLayout& right) {
    label(left, QStringLiteral("Доступный баланс"));
    label(left, money(balance_), "amount");
    card(left, account_, !cards_.empty() && account_ != cards_.cbegin()->first);
    label(right, QStringLiteral("Выберите операцию"), "section");
    right.addWidget(button(QStringLiteral("↓   Снять наличные"), QStringLiteral("withdraw"),
                           *this, [this] { startOperation(OperationKind::Withdraw); }, "action"));
    right.addWidget(button(QStringLiteral("↑   Внести наличные"), QStringLiteral("deposit"),
                           *this, [this] { startOperation(OperationKind::Deposit); }, "action"));
}

void AtmWindow::renderWithdraw(QVBoxLayout& left, QVBoxLayout& right) {
    label(left, QStringLiteral("Снять наличные"), "heading");
    label(left, QStringLiteral("Доступно на карте · ") + money(balance_));
    label(left, money(input_.toLongLong()), "amount");
    QHBoxLayout* presets = new QHBoxLayout;
    for (const int amount : {200, 500, 600}) {
        presets->addWidget(button(money(amount), QStringLiteral("sum") + number(amount),
                                  *this, [this, amount] {
            input_ = number(amount);
            error_.clear();
            render();
        }));
    }
    left.addLayout(presets);
    label(left, stock_.empty() ? QStringLiteral("Наличные закончились") : QStringLiteral("В кассе"));
    QStringList stock;
    for (CashBreakdown::const_reverse_iterator it = stock_.crbegin(); it != stock_.crend(); ++it) {
        stock.append(money(static_cast<Money>(it->first)) + QStringLiteral(" × ") + number(it->second));
    }
    if (!stock.isEmpty()) {
        label(left, stock.join(QStringLiteral("   ·   ")));
    }
    label(right, QStringLiteral("Введите сумму в рублях"));
    addKeypad(right);
    QPushButton* preview = button(QStringLiteral("Проверить выдачу"), QStringLiteral("next"),
                                  *this, [this] { next(); }, "primary");
    preview->setEnabled(input_.toLongLong() > 0);
    right.addWidget(preview);
}

void AtmWindow::renderDeposit(QVBoxLayout& left, QVBoxLayout& right) {
    label(left, QStringLiteral("Внести наличные"), "heading");
    label(left, money(cashTotal(cash_).value_or(0)), "amount");
    if (cash_.empty()) {
        label(left, QStringLiteral("Нажмите на номинал, чтобы добавить одну купюру или монету."));
    }
    for (CashBreakdown::const_reverse_iterator it = cash_.crbegin(); it != cash_.crend(); ++it) {
        QHBoxLayout* row = new QHBoxLayout;
        const Denomination denomination = it->first;
        const Money value = static_cast<Money>(denomination);
        label(*row, money(value) + QStringLiteral(" × ") + number(it->second));
        row->addWidget(button(QStringLiteral("−"), QStringLiteral("minus") + number(value),
                              *this, [this, denomination] { changeDeposit(denomination, -1); }));
        left.addLayout(row);
    }
    if (!cash_.empty()) {
        left.addWidget(button(QStringLiteral("Очистить"), QStringLiteral("clear"), *this, [this] {
            cash_.clear();
            error_.clear();
            render();
        }, "link"));
    }
    for (const bool coins : {false, true}) {
        label(right, coins ? QStringLiteral("Монеты") : QStringLiteral("Купюры"), "section");
        QGridLayout* denominations = new QGridLayout;
        int position = 0;
        for (const Money value : {1, 2, 5, 10, 50, 100, 200, 500, 1000, 2000, 5000}) {
            if ((value < 50) != coins) {
                continue;
            }
            const Denomination denomination = static_cast<Denomination>(value);
            denominations->addWidget(button(money(value), QStringLiteral("plus") + number(value),
                                            *this, [this, denomination] { changeDeposit(denomination, 1); }),
                                     position / 4, position % 4);
            ++position;
        }
        right.addLayout(denominations);
    }
    label(right, QStringLiteral("До 50 000 ₽ за операцию"));
    QPushButton* proceed = button(QStringLiteral("Продолжить"), QStringLiteral("next"),
                                  *this, [this] { next(); }, "primary");
    proceed->setEnabled(!cash_.empty());
    right.addWidget(proceed);
}

void AtmWindow::renderSummary(QVBoxLayout& left, QVBoxLayout& right) {
    const bool done = receipt_.has_value();
    const bool withdraw = operation_ == OperationKind::Withdraw;
    const Money amount = done ? receipt_->amount : cashTotal(cash_).value_or(0);
    if (done) {
        QLabel* success = label(left, QStringLiteral("✓"), "success");
        success->setAlignment(Qt::AlignCenter);
        success->setFixedSize(64, 64);
    }
    QString title = withdraw ? QStringLiteral("Подтвердите снятие") : QStringLiteral("Подтвердите взнос");
    if (done) {
        title = withdraw ? QStringLiteral("Заберите наличные") : QStringLiteral("Деньги зачислены");
    }
    label(left, title, "heading");
    label(left, money(amount), "amount");
    label(left, QStringLiteral("Карта ") + cardNumber(account_));
    const Money newBalance = done ? balance_ : balance_ + (withdraw ? -amount : amount);
    label(left, (done ? QStringLiteral("Баланс · ") : QStringLiteral("Баланс после операции · ")) + money(newBalance));
    const QString subtitle = withdraw ? QStringLiteral("К выдаче") : QStringLiteral("К зачислению");
    label(right, done ? QStringLiteral("Операция № ") + QString::number(static_cast<qulonglong>(receipt_->id))
                      : subtitle, "section");
    cashTray(right, done ? receipt_->cash : cash_);
    if (done) {
        right.addWidget(button(QStringLiteral("Завершить сеанс"), QStringLiteral("exit"),
                               *this, [this] { exitSession(); }, "primary"));
    } else {
        right.addWidget(button((withdraw ? QStringLiteral("Снять ") : QStringLiteral("Внести ")) + money(amount),
                               QStringLiteral("next"), *this, [this] { next(); }, "primary"));
    }
}

void AtmWindow::addKeypad(QVBoxLayout& layout) {
    QGridLayout* keys = new QGridLayout;
    for (int value = 1; value <= 9; ++value) {
        const QString digit = number(value);
        keys->addWidget(button(digit, digit, *this, [this, digit] { enterDigit(digit); }, "key"),
                        (value - 1) / 3, (value - 1) % 3);
    }
    keys->addWidget(button(QStringLiteral("Сброс"), QStringLiteral("clear"), *this, [this] {
        input_.clear();
        error_.clear();
        render();
    }), 3, 0);
    keys->addWidget(button(QStringLiteral("0"), QStringLiteral("0"), *this,
                           [this] { enterDigit(QStringLiteral("0")); }, "key"), 3, 1);
    QPushButton* erase = button(QStringLiteral("⌫"), QStringLiteral("erase"), *this, [this] {
        input_.chop(1);
        error_.clear();
        render();
    });
    erase->setAccessibleName(QStringLiteral("Удалить последнюю цифру"));
    keys->addWidget(erase, 3, 2);
    layout.addLayout(keys);
}

void AtmWindow::changeDeposit(Denomination denomination, Quantity delta) {
    error_.clear();
    const Money amount = cashTotal(cash_).value_or(0);
    if (!isValidOperationAmount(amount + static_cast<Money>(denomination)) && delta > 0) {
        error_ = message(AtmError::InvalidAmount);
    } else {
        Quantity& count = cash_[denomination];
        count += delta;
        if (count <= 0) {
            cash_.erase(denomination);
        }
    }
    render();
}

void AtmWindow::enterDigit(const QString& digit) {
    if ((page_ == Page::Login && !selected_.empty() && input_.size() < 4)
        || (page_ == Page::Withdraw && input_.size() < 5)) {
        input_ += digit;
        error_.clear();
        render();
    }
}

void AtmWindow::startOperation(OperationKind kind) {
    error_.clear();
    if (kind == OperationKind::Withdraw) {
        const LoadResult loaded = store_.load();
        const AtmState* state = std::get_if<AtmState>(&loaded);
        if (state == nullptr) {
            error_ = message(AtmError::StorageFailure);
            render();
            return;
        }
        stock_ = state->cash;
    }
    receipt_.reset();
    input_.clear();
    cash_.clear();
    operation_ = kind;
    page_ = kind == OperationKind::Withdraw ? Page::Withdraw : Page::Deposit;
    render();
}

void AtmWindow::back() {
    error_.clear();
    if (page_ == Page::Confirm) {
        page_ = operation_ == OperationKind::Withdraw ? Page::Withdraw : Page::Deposit;
    } else {
        receipt_.reset();
        page_ = Page::Menu;
    }
    render();
}

void AtmWindow::exitSession() {
    account_.clear();
    input_.clear();
    cash_.clear();
    stock_.clear();
    receipt_.reset();
    balance_ = 0;
    error_.clear();
    page_ = Page::Login;
    render();
}

void AtmWindow::next() {
    error_.clear();
    if (page_ == Page::Login && input_.size() == 4 && !selected_.empty()) {
        const LoginResult login = service_.login(selected_, input_.toStdString());
        input_.clear();
        if (const AccountId* account = std::get_if<AccountId>(&login)) {
            const BalanceResult balance = service_.balance(*account);
            if (const Money* value = std::get_if<Money>(&balance)) {
                account_ = *account;
                balance_ = *value;
                page_ = Page::Menu;
            } else {
                error_ = message(std::get<AtmError>(balance));
            }
        } else {
            error_ = message(std::get<AtmError>(login));
        }
    } else if (page_ == Page::Withdraw && input_.toLongLong() > 0) {
        WithdrawalPreview preview = service_.previewWithdrawal(account_, input_.toLongLong());
        if (CashBreakdown* cash = std::get_if<CashBreakdown>(&preview)) {
            cash_ = std::move(*cash);
            page_ = Page::Confirm;
        } else {
            error_ = message(std::get<AtmError>(preview));
        }
    } else if (page_ == Page::Deposit && !cash_.empty()) {
        const Money amount = cashTotal(cash_).value_or(0);
        if (amount <= std::numeric_limits<Money>::max() - balance_) {
            page_ = Page::Confirm;
        } else {
            error_ = message(AtmError::InvalidOperation);
        }
    } else if (page_ == Page::Confirm) {
        const bool withdraw = operation_ == OperationKind::Withdraw;
        OperationResult result = withdraw ? service_.withdraw(account_, input_.toLongLong())
                                          : service_.deposit(account_, cash_);
        if (OperationRecord* record = std::get_if<OperationRecord>(&result)) {
            balance_ += withdraw ? -record->amount : record->amount;
            receipt_ = std::move(*record);
            page_ = Page::Receipt;
        } else {
            error_ = message(std::get<AtmError>(result));
        }
    }
    render();
}

void AtmWindow::keyPressEvent(QKeyEvent* event) {
    const int key = event->key();
    if (key >= Qt::Key_0 && key <= Qt::Key_9 && (page_ == Page::Login || page_ == Page::Withdraw)) {
        enterDigit(number(key - Qt::Key_0));
    } else if (key == Qt::Key_Backspace && (page_ == Page::Login || page_ == Page::Withdraw)) {
        input_.chop(1);
        error_.clear();
        render();
    } else if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !event->isAutoRepeat()) {
        next();
    } else {
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

} // namespace bankomatix
