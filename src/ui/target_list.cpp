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

const char *kHeaders[ColCount] = {"批号", "类型", "距离", "方位", "速度 m/s", "质量", "状态"};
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
    setAlternatingRowColors(true);
    setShowGrid(false);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    verticalHeader()->setVisible(false);
    verticalHeader()->setDefaultSectionSize(30);
    horizontalHeader()->setStretchLastSection(true);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[ColCount] = {42, 64, 62, 60, 76, 46, 70};
    for (int column = 0; column < ColCount; ++column) {
        setColumnWidth(column, widths[column]);
    }
    setMinimumWidth(300);
    setMaximumHeight(300);

    connect(this, &QTableWidget::itemSelectionChanged, this, &TargetList::onSelectionChanged);
    connect(this, &QTableWidget::itemDoubleClicked, this, &TargetList::onItemDoubleClicked);
}

void TargetList::setTracks(const QVector<TrackItem> &tracks) {
    tracks_ = tracks;
    updating_ = true;
    setRowCount(static_cast<int>(tracks_.size()));
    const auto now = SymbolStyle::monotonicNowMs();
    for (int row = 0; row < tracks_.size(); ++row) {
        const TrackItem &t = tracks_[row];
        auto setCell = [this, row](int column, const QString &text) {
            auto *cell = item(row, column);
            if (!cell) {
                cell = new QTableWidgetItem;
                cell->setTextAlignment(Qt::AlignCenter);
                setItem(row, column, cell);
            }
            if (cell->text() != text) {
                cell->setText(text);
            }
        };
        QString state = QString::fromUtf8(SymbolStyle::trackStateName(t.trackType));
        if (t.receivedAtMs && t.receivedAtMs <= now && now - t.receivedAtMs >= SymbolStyle::kStaleMs) {
            state = QStringLiteral("停止更新");
        } else if (t.lostCount > 0) {
            state = QStringLiteral("丢失 %1").arg(t.lostCount);
        } else if (t.pointType != 0) {
            state = QStringLiteral("外推");
        }
        setCell(ColId, QString::number(t.trackId));
        setCell(ColType, QString::fromUtf8(SymbolStyle::typeName(t.targetType)));
        setCell(ColDistance, SymbolStyle::formatDistanceText(t.distance));
        setCell(ColAzimuth, QStringLiteral("%1°").arg(t.azimuth, 0, 'f', 1));
        setCell(ColSpeed, QString::number(t.speed, 'f', 1));
        setCell(ColQuality, QString::number(t.quality));
        setCell(ColState, state);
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
    if (keepRow >= 0 && !selectionModel()->isRowSelected(keepRow, {})) {
        selectRow(keepRow);
    } else if (keepRow < 0) {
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
    const auto rows = selectionModel()->selectedRows();
    selectedTrack_ = rows.isEmpty() ? 0 : tracks_[rows.first().row()].trackId;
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
