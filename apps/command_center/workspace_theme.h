#pragma once

#include <QString>

namespace radar::app {

inline QString workspaceStyle() {
    return QStringLiteral(R"(
        QWidget#workspace { background: #0b141c; color: #d8e5ed; }
        QWidget { color: #d8e5ed; font-size: 14px; }
        QWidget#detailContent, QWidget#detailViewport { background: #111f2a; }
        QWidget#configurationPage, QWidget#configurationViewport { background: #0b141c; }
        QFrame#topBar, QFrame#surface, QFrame#navigation {
            background: #111f2a; border: 1px solid #263b4b; border-radius: 9px;
        }
        QLabel#productName { font-size: 24px; font-weight: 700; color: #f0f7fa; }
        QLabel#sectionTitle { font-size: 15px; font-weight: 700; color: #eff6fa; }
        QLabel#minor, QLabel[detailRole="name"] { color: #9eb6c6; }
        QLabel[detailRole="value"] { color: #e0edf5; font-weight: 600; }
        QLabel#linkStatus { color: #a4ddcf; font-weight: 650; }
        QLabel#linkStatus[warning="true"] { color: #f3bf81; }
        QLabel#radarStatus { color: #adc6d5; }
        QLabel#simulationBanner, QLabel#statusLabel { color: #a4ddcf; }
        QLabel#errorLabel { color: #f2be83; }
        QToolButton#workspaceNavigation {
            background: transparent; border: 1px solid transparent; border-radius: 5px;
            color: #b9cfdb; padding: 11px 12px; text-align: left;
        }
        QToolButton#workspaceNavigation:checked {
            background: #21453f; color: #ecfff9; border-color: #409786;
        }
        QToolButton#workspaceNavigation:hover:!checked { background: #1c3445; color: #f1f8fb; }
        QSplitter::handle { background: #263b4b; border: 3px solid #0b141c; }
        QScrollArea { border: 0; background: transparent; }
        QTableWidget, QPlainTextEdit {
            background: #0f1b25; alternate-background-color: #132430;
            border: 1px solid #263b4b; gridline-color: #263b4b;
            selection-background-color: #245c53; selection-color: #f3fffb;
        }
        QHeaderView::section {
            background: #182b39; color: #c9dce7; padding: 6px;
            border: 0; border-bottom: 1px solid #314956;
        }
        QTableWidget::item { padding: 2px; }
        QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox, QPushButton {
            background: #192e3d; border: 1px solid #395366;
            border-radius: 5px; padding: 5px 9px; min-height: 20px;
        }
        QPushButton:hover { background: #25504e; border-color: #529f92; }
        QPushButton:pressed { background: #183e39; }
        QPushButton:disabled { background: #14232e; color: #7b93a4; border-color: #293d4a; }
        QPushButton#startSimulator, QPushButton#openSetup {
            background: #21544b; color: #e2fff6; border-color: #478f80;
        }
        QPushButton#startSimulator:disabled { background: #14232e; color: #7b93a4; }
        QComboBox QAbstractItemView, QToolTip {
            background: #192b38; color: #e0edf5; selection-background-color: #245c53;
        }
        QScrollBar:vertical { background: #101b24; width: 11px; }
        QScrollBar:horizontal { background: #101b24; height: 11px; }
        QScrollBar::handle { background: #436173; min-height: 24px; min-width: 24px; border-radius: 4px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QWidget:focus { outline-color: #69c7b2; }
    )");
}

} // namespace radar::app
