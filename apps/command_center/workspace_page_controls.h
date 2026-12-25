#pragma once

#include <QStringList>
#include <functional>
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
struct WorkspaceCommand {
    QString label;
    QString keywords;
    std::function<void()> run;
};
QPushButton *createPageJump(QWidget *toolbar, QStackedWidget &pages, const QStringList &pageNames,
                            const QList<WorkspaceCommand> &commands);

} // namespace radar::app
