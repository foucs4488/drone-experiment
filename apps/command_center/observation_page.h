#pragma once

#include "services/observation_dataset.h"

#include <QFutureWatcher>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QDialog;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSortFilterProxyModel;
class QSpinBox;
class QTableView;
class QTableWidget;

namespace radar::app {

class PlanPanel;
class ObservationTable;
class ObservationPlot;

class ObservationPage final : public QWidget {
public:
    explicit ObservationPage(QWidget *parent = nullptr, csv::InputFiles inputs = std::make_shared<csv::OpenInputs>());
    ~ObservationPage() override;
    void openCsv(const QString &path);
    void choosePlan();

private:
    void hideEvent(QHideEvent *) override;
    void configureScene();
    void pause();
    void activate(std::shared_ptr<const observation::Dataset> dataset);
    void showSnapshot();
    void showReading();
    void finishValidation();
    void validateFile(const QString &path);
    void showNextIssue();
    void saveTemplate();

    csv::InputFiles inputs_;
    std::shared_ptr<const observation::Dataset> builtIn_, imported_, active_;
    observation::Validation pending_;
    std::shared_ptr<csv::ImportControl> job_;
    QFutureWatcher<observation::Validation> watcher_;
    QTimer progressTimer_, playback_;
    QPushButton *play_, *step_, *rewind_, *scene_;
    int kind_ = 0, seed_ = 42, count_ = 8;
    std::shared_ptr<std::atomic_bool> sceneJob_;
    QComboBox *source_;
    QSpinBox *frame_;
    QLabel *time_;
    QLabel *metadata_;
    PlanPanel *plan_;
    ObservationTable *model_;
    ObservationPlot *plot_, *groupPlot_;
    QSortFilterProxyModel *proxy_;
    QTableView *table_;
    QPlainTextEdit *reading_;
    QDialog *dialog_;
    QLabel *file_;
    QProgressBar *progress_;
    QTableWidget *preview_;
    QPlainTextEdit *report_;
    QPushButton *recheck_, *nextIssue_;
    int issueIndex_ = -1;
    QPushButton *apply_;
    QPushButton *open_;
};

} // namespace radar::app
