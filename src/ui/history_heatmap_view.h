#pragma once

#include "services/history_heatmap.h"
#include <QImage>
#include <QWidget>

namespace radar::ui {

class HistoryHeatmapView final : public QWidget {
public:
    explicit HistoryHeatmapView(QWidget *parent);
    void reset(double rangeM, int side, qint64 start, const QString &id, const QString &category);
    void showUntil(const QVector<history::Record> &rows, qint64 end, const history::ReplayIndex *estimates);
    bool savePng(const QString &fileName);
    int total() const { return grid_.total(); }
private:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *) override;
    QRect plot() const;
    void showCellTip(QPoint pos);
    void clearCellTip();
    QPoint tipPosition_;
    QString tipText_;
    history::HistoryHeatmap grid_;
    QImage image_;
    QString caption_;
    qint64 startMs_ = 0;
};

} // namespace radar::ui
