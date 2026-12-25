#pragma once

#include "services/history_replay.h"
#include <QElapsedTimer>
#include <QWidget>
#include <utility>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTableWidget;
class QTimer;

namespace radar::ui {

struct PlaybackData {
    history::ImportResult dataset;
    history::ReplayIndex index;
    qint64 indexMs = 0;
};

class HistoryCanvas;
class HistoryHeatmapView;

class HistoryPlayback final : public QWidget {
public:
    explicit HistoryPlayback(QWidget *parent = nullptr, csv::InputFiles inputs = std::make_shared<csv::OpenInputs>());
    void load(PlaybackData data, const QString &source);
    void clear();
    void suspend();
    void leave();
    const history::ImportResult &dataset() const { return data_.dataset; }
    QString filterId() const;
    QString filterCategory() const;
    std::optional<std::pair<qint64, qint64>> filterTime() const;
private:
    friend class HistoryCanvas;
    void renderFrame();
    void resetHeatmap();
    void select(qsizetype index);
    void togglePlay();
    void changeWindow();
    QPointF position(qsizetype row) const;

    csv::InputFiles inputs_;
    PlaybackData data_;
    history::ReplayClock clock_;
    history::ReplayFrame frame_;
    QElapsedTimer elapsed_;
    QTimer *timer_;
    HistoryCanvas *canvas_;
    HistoryHeatmapView *heatmap_;
    QStackedWidget *views_;
    QCheckBox *showHeat_;
    QComboBox *heatScope_;
    QComboBox *heatGrid_;
    QPushButton *exportHeat_;
    QTableWidget *list_;
    QLabel *source_;
    QLabel *time_;
    QLabel *details_;
    QLineEdit *filter_;
    QComboBox *speed_;
    QLineEdit *category_;
    QDoubleSpinBox *start_;
    QDoubleSpinBox *end_;
    qint64 firstMs_ = 0;
    qint64 lastMs_ = 0;
    QCheckBox *estimate_;
    QPushButton *play_;
    QSlider *timeline_;
    QString selection_;
    qint64 selected_ = -1;
};

} // namespace radar::ui
