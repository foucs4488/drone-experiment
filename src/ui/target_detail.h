#pragma once

#include "view_types.h"

#include <QVector>
#include <QWidget>

class QLabel;

namespace radar::ui {

// S4：选中目标详情面板（只读）。setTrack 显示全字段；clearTrack 清空为占位符。
class TargetDetail : public QWidget {
    Q_OBJECT
public:
    explicit TargetDetail(QWidget *parent = nullptr);

    void setTrack(const TrackItem &track);
    void clearTrack();
    quint16 currentTrackId() const { return currentId_; }

private:
    void setValue(int index, const QString &text);
    QString styleName(QLabel *label);

    QVector<QLabel *> names_;
    QVector<QLabel *> values_;
    quint16 currentId_ = 0;
};

} // namespace radar::ui
