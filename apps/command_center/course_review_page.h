#pragma once

#include "decision/review_grouping.h"

#include <QString>
#include <QWidget>

class QComboBox;
class QLabel;
class QSpinBox;
class QPushButton;
class QTableWidget;
class QTimer;

namespace radar::ui {
class RadarView;
class TargetDetail;
}

namespace radar::app {

class CourseReviewPage final : public QWidget {
public:
    explicit CourseReviewPage(QWidget *parent = nullptr);
    void pause();

private:
    void resetScenario();
    void advanceFrame();
    void refreshTable();
    void selectObservation(quint16 id);
    void invalidateGroups();
    void generateGroups();
    void highlightGroup();

    std::optional<course::ReviewScenario> source_;
    course::ReviewBatch batch_;
    course::ReviewGrouping grouping_;
    quint16 selected_ = 0;
    QString activeScenario_;

    QComboBox *scenario_ = nullptr;
    QComboBox *filter_ = nullptr;
    QSpinBox *seed_ = nullptr;
    QSpinBox *count_ = nullptr;
    QSpinBox *groupCount_ = nullptr;
    QSpinBox *groupCapacity_ = nullptr;
    QLabel *summary_ = nullptr;
    QLabel *explanation_ = nullptr;
    QLabel *groupState_ = nullptr;
    QPushButton *step_ = nullptr;
    QPushButton *play_ = nullptr;
    QPushButton *generate_ = nullptr;
    QTableWidget *observations_ = nullptr;
    QTableWidget *groups_ = nullptr;
    QTimer *timer_ = nullptr;
    ui::RadarView *radar_ = nullptr;
    ui::TargetDetail *detail_ = nullptr;
};

} // namespace radar::app
