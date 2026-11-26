#include "target_list.h"

#include "symbol_style.h"

#include <QHeaderView>
#include <QTableWidgetItem>

namespace radar::ui {

namespace {
enum Column {
    ColId = 0,
    ColType,
    ColDistance,
    ColAzimuth,
    ColSpeed,
    ColQuality,
    ColState,
    ColCount
};

const char *kHeaders[ColCount] = {"批号", "类型", "距离", "方位", "速度", "质量", "状态"};
} // namespace

TargetList::TargetList(QWidget *parent) : QTableWidget(parent) {
    setColumnCount(ColCount);
    setHorizontalHeaderLabels({QString::fromUtf8(kHeaders[0]),
                               QString::fromUtf8(kHeaders[1]),
                               QString::fromUtf8(kHeaders[2]),
                               QString::fromUtf8(kHeaders[3]),
                               QString::fromUtf8(kHeaders[4]),
                               QString::fromUtf8(kHeaders[5]),
                               QString::fromUtf8(kHeaders[6])});
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setAlternatingRowColors(false);
    verticalHeader()->setVisible(false);
    horizontalHeader()->setStretchLastSection(true);
    horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    setMinimumWidth(330);
    setMaximumHeight(300);

    connect(this, &QTableWidget::itemSelectionChanged, this, &TargetList::onSelectionChanged);
    connect(this, &QTableWidget::itemDoubleClicked, this, &TargetList::onItemDoubleClicked);
}

void TargetList::setTracks(const QVector<TrackItem> &tracks) {
    tracks_ = tracks;
    updating_ = true;
    setRowCount(static_cast<int>(tracks_.size()));
    for (int row = 0; row < tracks_.size(); ++row) {
        const TrackItem &t = tracks_[row];
        auto makeItem = [](const QString &text) {
            auto *item = new QTableWidgetItem(text);
            item->setTextAlignment(Qt::AlignCenter);
            return item;
        };
        QString state = QString::fromUtf8(SymbolStyle::trackStateName(t.trackType));
        if (t.lostCount > 0) {
            state += QStringLiteral(" 丢%1").arg(t.lostCount);
        }
        setItem(row, ColId, makeItem(QString::number(t.trackId)));
        setItem(row, ColType, makeItem(QString::fromUtf8(SymbolStyle::typeName(t.targetType))));
        setItem(row, ColDistance, makeItem(SymbolStyle::formatDistanceText(t.distance)));
        setItem(row, ColAzimuth,
                makeItem(QStringLiteral("%1°").arg(t.azimuth, 0, 'f', 1)));
        setItem(row, ColSpeed, makeItem(QStringLiteral("%1 m/s").arg(t.speed, 0, 'f', 1)));
        setItem(row, ColQuality, makeItem(QString::number(t.quality)));
        setItem(row, ColState, makeItem(state));
    }
    // 保持原选中（若目标仍在）
    int keepRow = -1;
    if (selectedTrack_ != 0) {
        for (int row = 0; row < tracks_.size(); ++row) {
            if (tracks_[row].trackId == selectedTrack_) {
                keepRow = row;
                break;
            }
        }
    }
    if (keepRow >= 0) {
        selectRow(keepRow);
    } else {
        clearSelection();
        selectedTrack_ = 0;
    }
    updating_ = false;
}

void TargetList::setSelectedTrack(quint16 trackId) {
    if (trackId == selectedTrack_ && currentRow() >= 0) {
        return;
    }
    updating_ = true;
    if (trackId == 0) {
        clearSelection();
        selectedTrack_ = 0;
        updating_ = false;
        return;
    }
    for (int row = 0; row < tracks_.size(); ++row) {
        if (tracks_[row].trackId == trackId) {
            selectRow(row);
            setCurrentCell(row, 0);
            selectedTrack_ = trackId;
            break;
        }
    }
    updating_ = false;
}

const TrackItem *TargetList::trackAt(quint16 trackId) const {
    for (const TrackItem &t : tracks_) {
        if (t.trackId == trackId) {
            return &t;
        }
    }
    return nullptr;
}

void TargetList::onSelectionChanged() {
    if (updating_) {
        return;
    }
    const int row = currentRow();
    if (row < 0 || row >= tracks_.size()) {
        selectedTrack_ = 0;
        return;
    }
    selectedTrack_ = tracks_[row].trackId;
    emit targetSelected(selectedTrack_);
}

void TargetList::onItemDoubleClicked(QTableWidgetItem *item) {
    if (!item) {
        return;
    }
    const int row = item->row();
    if (row >= 0 && row < tracks_.size()) {
        emit targetActivated(tracks_[row].trackId);
    }
}

} // namespace radar::ui
