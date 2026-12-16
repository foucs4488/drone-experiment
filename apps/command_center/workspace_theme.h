#pragma once

#include <QColor>
#include <QFont>
#include <QPalette>
#include <QWidget>
#include <array>
#include <utility>

namespace radar::app {

struct ColorTokens {
    const char *background, *navigation, *panel, *secondary, *border, *text, *muted;
    const char *accent, *radar, *success, *warning, *error, *disabled, *selection;
};

class ThemeManager {
public:
    static void apply(QWidget &workspace, bool light) {
        static constexpr ColorTokens dark{
            "#0F172A", "#111827", "#1E293B", "#243247", "#334155", "#E5E7EB", "#94A3B8",
            "#3B82F6", "#22D3EE", "#22C55E", "#F59E0B", "#EF4444", "#64748B", "#233A5F"};
        static constexpr ColorTokens day{
            "#F4F6FA", "#EEF2F7", "#FFFFFF", "#EEF2F7", "#D8DEE9", "#1F2937", "#64748B",
            "#2563EB", "#0891B2", "#16A34A", "#D97706", "#DC2626", "#94A3B8", "#DFEAFD"};
        const auto &theme = light ? day : dark;
        QPalette palette;
        palette.setColor(QPalette::Window, QColor(theme.background));
        palette.setColor(QPalette::Base, QColor(theme.panel));
        palette.setColor(QPalette::AlternateBase, QColor(theme.secondary));
        palette.setColor(QPalette::Button, QColor(theme.secondary));
        palette.setColor(QPalette::Mid, QColor(theme.border));
        palette.setColor(QPalette::WindowText, QColor(theme.text));
        palette.setColor(QPalette::Text, QColor(theme.text));
        palette.setColor(QPalette::ButtonText, QColor(theme.text));
        palette.setColor(QPalette::PlaceholderText, QColor(theme.muted));
        palette.setColor(QPalette::Highlight, QColor(theme.selection));
        palette.setColor(QPalette::HighlightedText, QColor(theme.text));
        palette.setColor(QPalette::Link, QColor(theme.accent));
        palette.setColor(QPalette::ToolTipBase, QColor(theme.panel));
        palette.setColor(QPalette::ToolTipText, QColor(theme.text));
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            palette.setColor(QPalette::Disabled, role, QColor(theme.disabled));
        workspace.setPalette(palette);
        QFont font = workspace.font();
        font.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI"),
                          QStringLiteral("Noto Sans CJK SC"), QStringLiteral("sans-serif")});
        font.setPixelSize(13);
        workspace.setFont(font);
        workspace.setStyleSheet(componentStyles(theme));
    }

private:
    static QString componentStyles(const ColorTokens &theme) {
        auto css = QStringLiteral(R"(
            QWidget#workspace, QDialog { background: @bg@; color: @text@; }
            QFrame#navigation { background: @nav@; border-right: 1px solid @border@; }
            QFrame#topBar, QFrame#surface, QWidget#detailContent, QWidget#detailViewport,
            QTabWidget::pane {
                background: @panel@; border: 1px solid @border@; border-radius: 5px;
            }
            QLabel#productName { font-size: 20px; font-weight: 650; }
            QLabel#sectionTitle { font-size: 15px; font-weight: 650; }
            QLabel#minor, QLabel[detailRole="name"] { color: @muted@; font-size: 12px; }
            QLabel[detailRole="value"], QLabel#linkStatus { font-weight: 600; }
            QLabel#linkStatus { color: @success@; }
            QLabel#linkStatus[warning="true"] { color: @warning@; }
            QLabel#errorLabel { color: @error@; }
            QToolButton#workspaceNavigation {
                background: transparent; border: 1px solid transparent; border-radius: 4px;
                padding: 7px 10px; text-align: left; min-height: 16px;
            }
            QToolButton#workspaceNavigation:checked, QTabBar::tab:selected {
                background: @selection@; border-color: @accent@;
            }
            QToolButton#workspaceNavigation:hover:!checked { background: @secondary@; }
            QSplitter::handle { background: @border@; border: 3px solid @bg@; }
            QScrollArea { border: 0; background: transparent; }
            QTableView, QPlainTextEdit, QTextBrowser, QListView {
                background: @panel@; alternate-background-color: @secondary@;
                border: 1px solid @border@; gridline-color: @border@;
                selection-background-color: @selection@; selection-color: @text@;
            }
            QHeaderView::section, QTabBar::tab {
                background: @secondary@; color: @text@; padding: 6px 8px;
                border: 0; border-bottom: 1px solid @border@;
            }
            QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox, QPushButton {
                background: @secondary@; color: @text@; border: 1px solid @border@;
                border-radius: 5px; padding: 5px 8px; min-height: 20px;
            }
            QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus,
            QPushButton:focus, QToolButton:focus { border-color: @accent@; }
            QPushButton:hover { background: @selection@; border-color: @accent@; }
            QPushButton:pressed { border-color: @radar@; }
            QPushButton:disabled, QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled,
            QDoubleSpinBox:disabled { background: @panel@; color: @disabled@; }
            QPushButton#startSimulator:enabled, QPushButton#openSetup:enabled,
            QPushButton#applyObservationCsv:enabled { background: @selection@; border-color: @accent@; }
            QToolTip { background: @panel@; color: @text@; border: 1px solid @border@; }
            QScrollBar:vertical { background: @bg@; width: 12px; }
            QScrollBar:horizontal { background: @bg@; height: 12px; }
            QScrollBar::handle { background: @muted@; min-height: 24px; min-width: 24px; border-radius: 4px; }
            QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
            QProgressBar { background: @panel@; border: 1px solid @border@; text-align: center; }
            QProgressBar::chunk { background: @selection@; }
        )");
        const std::array<std::pair<const char *, const char *>, 14> substitutions{{
            {"@bg@", theme.background}, {"@nav@", theme.navigation}, {"@panel@", theme.panel},
            {"@secondary@", theme.secondary}, {"@border@", theme.border}, {"@text@", theme.text},
            {"@muted@", theme.muted}, {"@accent@", theme.accent}, {"@radar@", theme.radar},
            {"@success@", theme.success}, {"@warning@", theme.warning}, {"@error@", theme.error},
            {"@disabled@", theme.disabled}, {"@selection@", theme.selection}
        }};
        for (const auto &[token, value] : substitutions) css.replace(QLatin1String(token), QLatin1String(value));
        return css;
    }
};

} // namespace radar::app
