#include "workspace_page_controls.h"

#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace radar::app {
namespace {

int tabForPage(const QTabBar &tabs, int page) {
    for (int tab = 0; tab < tabs.count(); ++tab) {
        if (tabs.tabData(tab).toInt() == page) return tab;
    }
    return -1;
}

int addTab(QTabBar &tabs, const QStringList &names, int page) {
    const int tab = tabs.addTab(names.at(page));
    tabs.setTabData(tab, page);
    tabs.setTabToolTip(tab, QStringLiteral("%1 (Ctrl+%2)").arg(names.at(page)).arg(page + 1));
    auto *close = new QToolButton(&tabs);
    close->setObjectName(QStringLiteral("workspaceTabClose"));
    close->setText(QStringLiteral("×"));
    close->setFixedSize(18, 18);
    close->setAccessibleName(QStringLiteral("关闭 %1 标签").arg(names.at(page)));
    tabs.setTabButton(tab, QTabBar::RightSide, close);
    QObject::connect(close, &QToolButton::clicked, &tabs, [&tabs, close] {
        for (int index = 0; index < tabs.count(); ++index) {
            if (tabs.tabButton(index, QTabBar::RightSide) == close) {
                emit tabs.tabCloseRequested(index);
                return;
            }
        }
    });
    return tab;
}

void updateCloseButtons(QTabBar &tabs) {
    for (int tab = 0; tab < tabs.count(); ++tab)
        tabs.tabButton(tab, QTabBar::RightSide)->setVisible(tabs.count() > 1);
}

void saveTabs(const QTabBar &tabs, int currentPage, QSettings *settings) {
    if (!settings) return;
    QStringList order;
    for (int tab = 0; tab < tabs.count(); ++tab)
        order.append(QString::number(tabs.tabData(tab).toInt()));
    settings->setValue(QStringLiteral("workspace/openTabs"), order);
    settings->setValue(QStringLiteral("workspace/activePage"), currentPage);
}

} // namespace

WorkspacePages::WorkspacePages(QWidget *parent) : QStackedWidget(parent) {
    connect(this, &QStackedWidget::currentChanged, this, [this] { updateGeometry(); });
}

QSize WorkspacePages::minimumSizeHint() const {
    auto hint = QStackedWidget::minimumSizeHint();
    if (auto *page = currentWidget()) {
        const auto active = page->minimumSizeHint().expandedTo(page->minimumSize());
        hint.setHeight(std::min(hint.height(), active.height()));
    }
    return hint;
}

void connectPageTabs(QTabBar &tabs, QStackedWidget &pages, const QStringList &names, QSettings *settings) {
    tabs.setObjectName(QStringLiteral("workspaceTabs"));
    tabs.setAccessibleName(QStringLiteral("已打开的工作区页面"));
    tabs.setDocumentMode(true);
    tabs.setExpanding(false);
    tabs.setMovable(true);
    tabs.setUsesScrollButtons(true);
    tabs.setElideMode(Qt::ElideRight);
    tabs.setDrawBase(false);
    if (settings) {
        const auto order = settings->value(QStringLiteral("workspace/openTabs")).toStringList();
        for (const auto &entry : order) {
            bool valid = false;
            const int page = entry.toInt(&valid);
            if (valid && page >= 0 && page < names.size() && tabForPage(tabs, page) == -1)
                addTab(tabs, names, page);
        }
    }
    const auto selectPage = [&tabs, names](int page) {
        if (page < 0 || page >= names.size()) return;
        const QSignalBlocker block(&tabs);
        const int existing = tabForPage(tabs, page);
        tabs.setCurrentIndex(existing >= 0 ? existing : addTab(tabs, names, page));
        updateCloseButtons(tabs);
    };
    const int savedPage = settings ? settings->value(QStringLiteral("workspace/activePage"), 0).toInt() : 0;
    const int startingPage = std::clamp(savedPage, 0, int(names.size()) - 1);
    selectPage(startingPage);
    pages.setCurrentIndex(startingPage);

    QObject::connect(&pages, &QStackedWidget::currentChanged, &tabs, [selectPage, &tabs, settings](int page) {
        selectPage(page);
        saveTabs(tabs, page, settings);
    });
    QObject::connect(&tabs, &QTabBar::currentChanged, &pages, [&tabs, &pages](int tab) {
        if (tab >= 0) pages.setCurrentIndex(tabs.tabData(tab).toInt());
    });
    QObject::connect(&tabs, &QTabBar::tabMoved, &pages, [&tabs, &pages, settings] {
        saveTabs(tabs, pages.currentIndex(), settings);
    });
    for (int direction : {-1, 1}) {
        auto *cycle = new QShortcut(QKeySequence(direction > 0 ? "Ctrl+Tab" : "Ctrl+Shift+Tab"), tabs.window());
        QObject::connect(cycle, &QShortcut::activated, &tabs, [&tabs, direction] {
            if (tabs.isVisible() && tabs.count() > 1)
                tabs.setCurrentIndex((tabs.currentIndex() + direction + tabs.count()) % tabs.count());
        });
    }
    auto *close = new QShortcut(QKeySequence("Ctrl+W"), tabs.window());
    QObject::connect(close, &QShortcut::activated, &tabs, [&tabs] {
        if (tabs.isVisible() && tabs.count() > 1) emit tabs.tabCloseRequested(tabs.currentIndex());
    });
    QObject::connect(&tabs, &QTabBar::tabCloseRequested, &pages, [&tabs, &pages, settings](int index) {
        if (tabs.count() <= 1) return;
        {
            const QSignalBlocker block(&tabs);
            tabs.removeTab(index);
            updateCloseButtons(tabs);
        }
        pages.setCurrentIndex(tabs.tabData(tabs.currentIndex()).toInt());
        saveTabs(tabs, pages.currentIndex(), settings);
    });
}

QPushButton *createPageJump(QWidget *toolbar, QStackedWidget &pages, const QStringList &names) {
    auto *jump = new QPushButton(QStringLiteral("快速跳转    Ctrl+P"), toolbar);
    jump->setObjectName(QStringLiteral("workspaceQuickJump"));
    jump->setMinimumWidth(300);
    auto *popup = new QDialog(toolbar, Qt::Dialog | Qt::FramelessWindowHint);
    popup->setObjectName(QStringLiteral("workspaceJumpDialog"));
    popup->setWindowTitle(QStringLiteral("快速跳转"));
    popup->setAttribute(Qt::WA_WindowPropagation);
    popup->resize(448, 330);
    auto *layout = new QVBoxLayout(popup);
    layout->setContentsMargins(12, 12, 12, 12);
    auto *filter = new QLineEdit(popup);
    filter->setObjectName(QStringLiteral("workspaceJumpFilter"));
    filter->setPlaceholderText(QStringLiteral("输入页面名称…"));
    filter->setAccessibleName(QStringLiteral("筛选工作区页面"));
    auto *results = new QListWidget(popup);
    results->setObjectName(QStringLiteral("workspaceJumpResults"));
    results->setAlternatingRowColors(true);
    auto *hint = new QLabel(QStringLiteral("↑↓ 选择   Enter 打开   Esc 关闭"), popup);
    hint->setObjectName(QStringLiteral("minor"));
    layout->addWidget(filter);
    layout->addWidget(results, 1);
    layout->addWidget(hint);
    const auto update = [popup, results, hint, names](const QString &text) {
        results->clear();
        for (int page = 0; page < names.size(); ++page) {
            if (!names.at(page).contains(text.trimmed(), Qt::CaseInsensitive)) continue;
            auto *item = new QListWidgetItem(QStringLiteral("%1    Ctrl+%2").arg(names.at(page)).arg(page + 1), results);
            item->setData(Qt::UserRole, page);
        }
        if (results->count()) results->setCurrentRow(0);
        results->setVisible(results->count() != 0);
        results->setFixedHeight(qMax(1, results->count()) * 30 + 2);
        hint->setText(results->count() ? QStringLiteral("↑↓ 选择   Enter 打开   Esc 关闭")
                                      : QStringLiteral("没有匹配的页面"));
        popup->resize(448, popup->sizeHint().height());
    };
    const auto choose = [&pages, popup](QListWidgetItem *item) {
        if (!item) return;
        pages.setCurrentIndex(item->data(Qt::UserRole).toInt());
        popup->accept();
    };
    QObject::connect(filter, &QLineEdit::textChanged, popup, update);
    QObject::connect(results, &QListWidget::itemActivated, popup, choose);
    QObject::connect(results, &QListWidget::itemClicked, popup, choose);
    QObject::connect(filter, &QLineEdit::returnPressed, popup, [results, choose] { choose(results->currentItem()); });
    for (const int delta : {-1, 1}) {
        auto *key = new QShortcut(QKeySequence(delta < 0 ? Qt::Key_Up : Qt::Key_Down), filter);
        key->setContext(Qt::WidgetShortcut);
        QObject::connect(key, &QShortcut::activated, results, [results, delta] {
            if (results->count()) {
                const int next = std::clamp(results->currentRow() + delta, 0, results->count() - 1);
                results->setCurrentRow(next);
            }
        });
    }
    const auto show = [toolbar, popup, filter, update] {
        filter->clear();
        update({});
        const auto *window = toolbar->window();
        popup->move(window->mapToGlobal(QPoint((window->width() - popup->width()) / 2, toolbar->height() + 8)));
        popup->open();
        filter->setFocus();
    };
    QObject::connect(jump, &QPushButton::clicked, popup, show);
    auto *key = new QShortcut(QKeySequence(QStringLiteral("Ctrl+P")), toolbar->window());
    QObject::connect(key, &QShortcut::activated, popup, show);
    return jump;
}

} // namespace radar::app
