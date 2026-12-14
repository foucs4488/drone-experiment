#pragma once

#include "decision/recording_groups.h"
#include "decision/recording_metrics.h"
#include "ui/view_types.h"

#include <QFutureWatcher>
#include <QVector>
#include <QWidget>
#include <memory>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QTableWidget;
class QTimer;

namespace radar::ui {
class RadarView;
}

namespace radar::app {

class RecordingAssessmentPage final : public QWidget {
    Q_OBJECT
public:
    explicit RecordingAssessmentPage(QWidget *parent = nullptr);
    ~RecordingAssessmentPage() override;
    void pause();
    QString exportRun(const QString &directory, QString *error = nullptr) const;

private:
    struct Run {
        course::RecordingContext context;
        course::RecordingRiskConfig riskConfig;
        course::RecordingGroupingConfig groupConfig;
        QString scenario;
        QString error;
        int targetCount = 0;
        int playbackSpeed = 1;
        std::int64_t elapsedMs = 0;
        double runtimeMs = 0;
        QVector<ui::TrackItem> display;
        course::RecordingRiskBatch risk;
        std::array<course::RankingEvaluation, 3> evaluation;
        std::array<course::RecordingGrouping, 3> groups;
    };

    void initialize();
    void advance();
    void assess();
    void finish();
    void cancel();
    void showRanking();
    void showGroups();
    void selectObservation(quint16 id);
    void updateActions();

    std::vector<course::SimulatedReviewFrame> frames_;
    std::optional<Run> run_;
    std::shared_ptr<course::RecordingGroupingControl> control_;
    QFutureWatcher<Run> watcher_;
    quint16 selected_ = 0;
    bool configured_ = false;
    bool pending_ = false;
    bool rendering_ = false;

    QComboBox *scenario_ = nullptr;
    QComboBox *rankingMethod_ = nullptr;
    QComboBox *groupingMethod_ = nullptr;
    QComboBox *speed_ = nullptr;
    QSpinBox *seed_ = nullptr;
    QSpinBox *count_ = nullptr;
    QSpinBox *groups_ = nullptr;
    QSpinBox *capacity_ = nullptr;
    std::array<QDoubleSpinBox *, course::kRecordingFeatures> weights_{};
    QSlider *timeline_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *explanation_ = nullptr;
    QLabel *comparison_ = nullptr;
    QProgressBar *progress_ = nullptr;
    QPushButton *play_ = nullptr;
    QPushButton *step_ = nullptr;
    QPushButton *evaluate_ = nullptr;
    QPushButton *cancel_ = nullptr;
    QPushButton *export_ = nullptr;
    QTableWidget *ranking_ = nullptr;
    QTableWidget *groupTable_ = nullptr;
    QTimer *timer_ = nullptr;
    QTimer *progressTimer_ = nullptr;
    ui::RadarView *radar_ = nullptr;
};

} // namespace radar::app
