#pragma once

#include "workspace_page_controls.h"
#include "services/source_file.h"
#include <QObject>

class QComboBox;
class QDialog;
class QMimeData;
class QToolButton;

namespace radar::ui { class HistoryPage; }

namespace radar::app {
class ObservationPage;

// File routes and local actions only. The command palette never interprets shell input.
class WorkspaceTools final : public QObject {
public:
    WorkspaceTools(QWidget &window, QStackedWidget &pages, ui::HistoryPage &history, ObservationPage &observations,
                   csv::InputFiles inputs);
    QList<WorkspaceCommand> commands(QToolButton *log, QComboBox *theme);
    void showHelp();
private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void chooseRoute(const QString &path = {});
    void preview(bool strict, const QString &path);
    QWidget &window_;
    QStackedWidget &pages_;
    ui::HistoryPage &history_;
    ObservationPage &observations_;
    csv::InputFiles inputs_;
    QDialog *guide_ = nullptr;
};

} // namespace radar::app
