#pragma once

#include <QPainter>
#include <QToolButton>

namespace radar::app {

enum class WorkspaceIcon { Radar, Controls, Review, Monitor, History, Scenario, Analysis, Document };

class WorkspaceNavigationButton final : public QToolButton {
public:
    explicit WorkspaceNavigationButton(WorkspaceIcon icon, QWidget *parent) : QToolButton(parent), icon_(icon) {
        setFixedHeight(34);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }
    void setCompact(bool compact) {
        compact_ = compact;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto panel = palette();
        const auto accent = panel.color(QPalette::Accent);
        const auto textColor = panel.color(QPalette::WindowText);
        const auto inner = QRectF(rect()).adjusted(3, 1, -3, -1);
        if (isChecked() || underMouse() || hasFocus()) {
            p.setPen(hasFocus() && !isChecked() ? QPen(accent) : QPen(Qt::NoPen));
            p.setBrush(isChecked() ? panel.highlight() : panel.alternateBase());
            p.drawRoundedRect(inner, 4, 4);
        }
        if (isChecked()) p.fillRect(QRectF(3, 8, 2, height() - 16), accent);
        p.save();
        p.translate(compact_ ? (width() - 18) / 2.0 : 12.0, (height() - 18) / 2.0);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(isChecked() ? accent : textColor, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        drawIcon(p);
        p.restore();
        if (compact_) return;
        auto labelFont = font();
        labelFont.setWeight(isChecked() ? QFont::DemiBold : QFont::Normal);
        p.setFont(labelFont);
        p.setPen(textColor);
        p.drawText(QRect(39, 0, width() - 45, height()), Qt::AlignVCenter, text());
    }

private:
    void drawIcon(QPainter &p) const {
        switch (icon_) {
        case WorkspaceIcon::Radar:
            p.drawEllipse(QRectF(2, 2, 14, 14));
            p.drawEllipse(QRectF(5, 5, 8, 8));
            p.drawLine(QPointF(9, 9), QPointF(15, 4));
            break;
        case WorkspaceIcon::Controls:
            p.drawLine(QPointF(2, 5), QPointF(16, 5));
            p.drawLine(QPointF(2, 13), QPointF(16, 13));
            p.drawLine(QPointF(6, 2), QPointF(6, 8));
            p.drawLine(QPointF(12, 10), QPointF(12, 16));
            break;
        case WorkspaceIcon::Review:
            p.drawRoundedRect(QRectF(3, 3, 12, 12), 2, 2);
            p.drawPolyline(QPolygonF(QList<QPointF>{{6, 9}, {8, 11}, {12, 7}}));
            break;
        case WorkspaceIcon::Monitor:
            p.drawPolyline(QPolygonF(QList<QPointF>{{1, 10}, {4, 10}, {7, 4}, {10, 14}, {13, 8}, {17, 8}}));
            break;
        case WorkspaceIcon::History:
            p.drawEllipse(QRectF(2, 2, 14, 14));
            p.drawPolyline(QPolygonF(QList<QPointF>{{9, 5}, {9, 9}, {12, 10}}));
            break;
        case WorkspaceIcon::Scenario:
            p.drawPolyline(QPolygonF(QList<QPointF>{{2, 14}, {7, 9}, {11, 12}, {16, 4}}));
            p.drawPolyline(QPolygonF(QList<QPointF>{{12, 4}, {16, 4}, {16, 8}}));
            break;
        case WorkspaceIcon::Analysis:
            p.drawLine(QPointF(5, 14), QPointF(5, 8));
            p.drawLine(QPointF(9, 14), QPointF(9, 4));
            p.drawLine(QPointF(13, 14), QPointF(13, 6));
            p.drawLine(QPointF(2, 16), QPointF(16, 16));
            break;
        case WorkspaceIcon::Document:
            p.drawRoundedRect(QRectF(4, 2, 10, 14), 1.5, 1.5);
            p.drawLine(QPointF(7, 6), QPointF(11, 6));
            p.drawLine(QPointF(7, 9), QPointF(11, 9));
            p.drawLine(QPointF(7, 12), QPointF(10, 12));
            break;
        }
    }

    WorkspaceIcon icon_;
    bool compact_ = false;
};

} // namespace radar::app
