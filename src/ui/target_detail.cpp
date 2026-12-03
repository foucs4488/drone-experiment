#include "target_detail.h"

#include "symbol_style.h"

#include <QGridLayout>
#include <QLabel>
#include <QSizePolicy>

namespace radar::ui {

namespace {
const char *kFieldNames[] = {"批号",   "类型",   "尺寸",   "状态",   "点型",
                             "质量",   "丢失",   "距离",   "方位",   "俯仰",
                             "速度",   "航向",   "强度",   "位置",   "帧龄"};
constexpr int kFieldCount = static_cast<int>(sizeof(kFieldNames) / sizeof(kFieldNames[0]));

} // namespace

TargetDetail::TargetDetail(QWidget *parent) : QWidget(parent) {
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(2, 0, 2, 2);
    grid->setHorizontalSpacing(7);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    const auto addSection = [this, grid](int row, const QString &text) {
        auto *title = new QLabel(text, this);
        title->setObjectName(QStringLiteral("minor"));
        QFont font = title->font();
        font.setBold(true);
        title->setFont(font);
        grid->addWidget(title, row, 0, 1, 4);
    };
    addSection(0, QStringLiteral("识别与质量"));
    addSection(5, QStringLiteral("位置与运动"));
    constexpr int rows[] = {1, 1, 2, 2, 3, 3, 4, 6, 6, 7, 7, 8, 8, 9, 4};
    constexpr int columns[] = {0, 2, 0, 2, 0, 2, 0, 0, 2, 0, 2, 0, 2, 0, 2};

    names_.reserve(kFieldCount);
    values_.reserve(kFieldCount);
    for (int i = 0; i < kFieldCount; ++i) {
        auto *name = new QLabel(QString::fromUtf8(kFieldNames[i]), this);
        auto *value = new QLabel(QStringLiteral("—"), this);
        name->setProperty("detailRole", "name");
        value->setProperty("detailRole", "value");
        value->setTextFormat(Qt::PlainText);
        value->setWordWrap(true);
        grid->addWidget(name, rows[i], columns[i], Qt::AlignLeft);
        grid->addWidget(value, rows[i], columns[i] + 1, 1, i == 13 ? 3 : 1);
        names_.append(name);
        values_.append(value);
    }
    grid->setRowStretch(10, 1);
    clearTrack();
}

void TargetDetail::setValue(int index, const QString &text) {
    if (index >= 0 && index < values_.size()) {
        values_[index]->setText(text);
    }
}

void TargetDetail::setTrack(const TrackItem &t) {
    currentId_ = t.trackId;
    setValue(0, QString::number(t.trackId));
    setValue(1, QStringLiteral("%1 (%2)")
                    .arg(QString::fromUtf8(SymbolStyle::typeName(t.targetType)))
                    .arg(t.targetType));
    setValue(2, QString::fromUtf8(SymbolStyle::sizeName(t.targetSize)));
    setValue(3, QString::fromUtf8(SymbolStyle::trackStateName(t.trackType)));
    setValue(4, QString::fromUtf8(SymbolStyle::pointTypeName(t.pointType)));
    setValue(5, QStringLiteral("%1 / 100").arg(t.quality));
    setValue(6, QStringLiteral("%1 次").arg(t.lostCount));
    setValue(7, SymbolStyle::formatDistanceText(t.distance));
    setValue(8, QStringLiteral("%1°").arg(t.azimuth, 0, 'f', 1));
    setValue(9, QStringLiteral("%1°").arg(t.elevation, 0, 'f', 1));
    setValue(10, QStringLiteral("%1 m/s").arg(t.speed, 0, 'f', 1));
    setValue(11, QStringLiteral("%1°").arg(t.heading, 0, 'f', 1));
    setValue(12, QStringLiteral("%1 dB").arg(t.intensity, 0, 'f', 1));
    setValue(13, t.insValid ? QStringLiteral("%1°, %2° · %3 m")
                                   .arg(t.longitude, 0, 'f', 5)
                                   .arg(t.latitude, 0, 'f', 5)
                                   .arg(t.altitude, 0, 'f', 0)
                            : QStringLiteral("极坐标定位"));
    if (t.receivedAtMs == 0) {
        setValue(14, QStringLiteral("—"));
    } else {
        const quint64 now = SymbolStyle::monotonicNowMs();
        const quint64 ageMs = now > t.receivedAtMs ? now - t.receivedAtMs : 0;
        setValue(14, ageMs < 100 ? QStringLiteral("刚刚")
                                 : QStringLiteral("%1 s 前").arg(ageMs / 1000.0, 0, 'f', 1));
    }
}

void TargetDetail::clearTrack() {
    currentId_ = 0;
    for (QLabel *value : values_) {
        value->setText(QStringLiteral("—"));
    }
}

} // namespace radar::ui
