#pragma once

#include <QStringList>
#include <QStackedWidget>

class QPushButton;
class QSettings;
class QTabBar;
class QWidget;

namespace radar::app {

class WorkspacePages final : public QStackedWidget {
public:
    explicit WorkspacePages(QWidget *parent);
    QSize minimumSizeHint() const override;
};

void connectPageTabs(QTabBar &tabs, QStackedWidget &pages, const QStringList &pageNames, QSettings *settings);
QPushButton *createPageJump(QWidget *toolbar, QStackedWidget &pages, const QStringList &pageNames);

} // namespace radar::app
