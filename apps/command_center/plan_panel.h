#pragma once
#include "decision/course_plan.h"
#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;
class QSpinBox;
class QTableView;

namespace radar::app {
class PlanTable;

class PlanPanel final : public QWidget {
public:
    explicit PlanPanel(QWidget *parent);
    ~PlanPanel() override;
    void reset(std::shared_ptr<const observation::EvaluationDataset> data, int frame);
    void attachPlot(QWidget *plot);
    void pick(quint16 id);
    std::function<void(const course::Plan &, int)> highlight;
    void exportTo(const QString &path);
private:
    struct Change { int row, from, to; };
    void clear();
    void updateActions();
    void run();
    void configure();
    void record(const QString &message);
    void cancel();
    void undo();
    void redo();
    void showGroup();

    std::shared_ptr<const observation::EvaluationDataset> data_;
    int frame_ = -1;
    course::Settings settings_;
    std::shared_ptr<std::atomic_bool> job_;
    bool confirmed_ = false;
    QVector<Change> changes_, future_;
    QStringList events_;
    PlanTable *model_;
    QTableView *table_;
    QSpinBox *destination_;
    QLabel *status_;
    QPushButton *settingsButton_, *run_, *move_, *undo_, *redo_, *confirm_, *export_, *history_, *groups_;
};
}
