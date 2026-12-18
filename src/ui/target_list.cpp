#include "target_list.h"

#include "symbol_style.h"

#include <algorithm>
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
    setWordWrap(false);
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

    horizontalHeader()->setSectionsClickable(true);
    horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    horizontalHeader()->setSortIndicatorShown(true);
    connect(horizontalHeader(), &QHeaderView::sortIndicatorChanged, this, &TargetList::refreshRows);
    connect(this, &QTableWidget::itemSelectionChanged, this, &TargetList::onSelectionChanged);
    connect(this, &QTableWidget::itemDoubleClicked, this, &TargetList::onItemDoubleClicked);
}

void TargetList::setTracks(const QVector<TrackItem> &tracks) {
    all_ = tracks;
    refreshRows();
}

void TargetList::setFilter(const QString &filter) {
    filter_ = filter.trimmed();
    refreshRows();
}

void TargetList::refreshRows() {
    updating_ = true;
    tracks_ = all_;
    if (!filter_.isEmpty()) {
        tracks_.removeIf([this](const TrackItem &t) {
            return !QString::number(t.trackId).contains(filter_) &&
                   !QString::fromUtf8(SymbolStyle::typeName(t.targetType)).contains(filter_);
        });
    }
    const int column = horizontalHeader()->sortIndicatorSection();
    const auto now = SymbolStyle::monotonicNowMs();
    const auto stateOf = [now](const TrackItem &t) {
        if (t.receivedAtMs && t.receivedAtMs <= now && now - t.receivedAtMs >= SymbolStyle::kStaleMs)
            return QStringLiteral("停止更新");
        if (t.lostCount > 0) return QStringLiteral("丢失 %1").arg(t.lostCount);
        if (t.pointType != 0) return QStringLiteral("外推");
        return QString::fromUtf8(SymbolStyle::trackStateName(t.trackType));
    };
    if (column >= 0) {
        const bool asc = horizontalHeader()->sortIndicatorOrder() == Qt::AscendingOrder;
        std::sort(tracks_.begin(), tracks_.end(), [&](const TrackItem &a, const TrackItem &b) {
            const auto compare = [&](auto x, auto y) {
                if (x == y) return a.trackId < b.trackId;
                return asc ? x < y : y < x;
            };
            switch (column) {
            case ColType: return compare(a.targetType, b.targetType);
            case ColDistance: return compare(a.distance, b.distance);
            case ColAzimuth: return compare(a.azimuth, b.azimuth);
            case ColSpeed: return compare(a.speed, b.speed);
            case ColQuality: return compare(a.quality, b.quality);
            case ColState: return compare(stateOf(a), stateOf(b));
            default: return compare(a.trackId, b.trackId);
            }
        });
    }
    setRowCount(static_cast<int>(tracks_.size()));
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
        const auto state = stateOf(t);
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
        if (!trackAt(selectedTrack_)) selectedTrack_ = 0;
    }
    updating_ = false;
}

void TargetList::setSelectedTrack(quint16 trackId) {
    if (trackId == selectedTrack_ && currentRow() >= 0 && selectionModel()->isRowSelected(currentRow(), {})) {
        return;
    }
    updating_ = true;
    selectedTrack_ = trackAt(trackId) ? trackId : 0;
    clearSelection();
    if (trackId == 0) {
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
    for (const TrackItem &t : all_) {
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
