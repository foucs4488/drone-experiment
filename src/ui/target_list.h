#pragma once

#include "view_types.h"

#include <QTableWidget>
#include <QVector>

class QTableWidgetItem;

namespace radar::ui {

// S4：目标列表（批号/类型/距离/方位/速度/质量/状态），只读表格。
// 与 RadarView 双向选中同步：
//   列表单击 → targetSelected；地图点选由外部调 setSelectedTrack 同步高亮。
class TargetList : public QTableWidget {
    Q_OBJECT
public:
    explicit TargetList(QWidget *parent = nullptr);

    // 表格排序和筛选只改变可见行，原始快照保留供地图联动。
    void setFilter(const QString &filter);
    void setTracks(const QVector<TrackItem> &tracks);
    // 高亮指定行（0 = 清除选中），不发信号
    void setSelectedTrack(quint16 trackId);
    quint16 selectedTrack() const { return selectedTrack_; }

    const TrackItem *trackAt(quint16 trackId) const;
    const QVector<TrackItem> &tracks() const { return tracks_; }

signals:
    void targetSelected(quint16 trackId);   // 单击选中
    void targetActivated(quint16 trackId);  // 双击/回车

private slots:
    void onSelectionChanged();
    void onItemDoubleClicked(QTableWidgetItem *item);

private:
    void refreshRows();
    QString filter_;
    QVector<TrackItem> all_, tracks_;
    quint16 selectedTrack_ = 0;
    bool updating_ = false; // 程序化改选中时抑制信号回环
};

} // namespace radar::ui
