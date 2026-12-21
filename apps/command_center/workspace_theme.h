#pragma once

#include <QColor>
#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QVariant>
#include <QWidget>
#include <QEvent>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif
#include <array>
#include <utility>

namespace radar::app {

#ifdef Q_OS_WIN
// Keep native resize handles, snapping and accessibility. Older DWM versions
// ignore the optional caption and border colors.
class WindowChrome final : public QObject {
public:
    explicit WindowChrome(QObject *parent) : QObject(parent) { qApp->installEventFilter(this); }
    void updateFrame(QWidget *window) {
        if (!window->isWindow() || !window->windowHandle() ||
            (window->windowType() != Qt::Window && window->windowType() != Qt::Dialog)) return;
        const HWND handle = reinterpret_cast<HWND>(window->winId());
        const BOOL dark = qApp->palette().window().color().lightness() < 128;
        const auto nativeColor = [](QColor c) { return RGB(c.red(), c.green(), c.blue()); };
        const COLORREF border = nativeColor(qApp->palette().mid().color());
        const COLORREF caption = nativeColor(qApp->palette().dark().color());
        DwmSetWindowAttribute(handle, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(handle, 34, &border, sizeof(border));
        DwmSetWindowAttribute(handle, 35, &caption, sizeof(caption));
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        if (event->type() == QEvent::Show && obj->isWidgetType()) updateFrame(static_cast<QWidget *>(obj));
        return false;
    }
};
#endif

struct ColorTokens {
    const char *background, *navigation, *panel, *secondary, *border, *text, *muted;
    const char *accent, *radar, *success, *warning, *error, *disabled, *selection;
};

class ThemeManager {
public:
    static void apply(QWidget &workspace, int index) {
        static constexpr ColorTokens graphite{
            "#1E1F22", "#2B2D30", "#232427", "#2B2D30", "#414348", "#DFE1E5", "#A8ADBD",
            "#6C9EFF", "#65C8B5", "#73BB83", "#E8B052", "#FA7883", "#858993", "#304768"};
        static constexpr ColorTokens navy{
            "#0F172A", "#111827", "#1E293B", "#243247", "#334155", "#E5E7EB", "#94A3B8",
            "#3B82F6", "#22D3EE", "#22C55E", "#F59E0B", "#EF4444", "#64748B", "#233A5F"};
        static constexpr ColorTokens day{
            "#F7F8FA", "#F0F1F3", "#FFFFFF", "#F4F5F7", "#DADCE0", "#25272B", "#61666F",
            "#285FC2", "#087668", "#20844B", "#A65C04", "#B82C35", "#81858D", "#D9E7FF"};
        const auto &theme = index == 1 ? day : index == 2 ? navy : graphite;
        QPalette palette;
        palette.setColor(QPalette::Window, QColor(theme.background));
        palette.setColor(QPalette::Base, QColor(theme.panel));
        palette.setColor(QPalette::AlternateBase, QColor(theme.secondary));
        palette.setColor(QPalette::Button, QColor(theme.secondary));
        palette.setColor(QPalette::Mid, QColor(theme.border));
        palette.setColor(QPalette::Light, QColor(theme.border));
        palette.setColor(QPalette::Midlight, QColor(theme.secondary));
        palette.setColor(QPalette::Dark, QColor(theme.navigation));
        palette.setColor(QPalette::Shadow, QColor(theme.background));
        palette.setColor(QPalette::BrightText, QColor(theme.text));
        palette.setColor(QPalette::WindowText, QColor(theme.text));
        palette.setColor(QPalette::Text, QColor(theme.text));
        palette.setColor(QPalette::ButtonText, QColor(theme.text));
        palette.setColor(QPalette::PlaceholderText, QColor(theme.muted));
        palette.setColor(QPalette::Highlight, QColor(theme.selection));
        palette.setColor(QPalette::HighlightedText, QColor(theme.text));
        palette.setColor(QPalette::Link, QColor(theme.accent));
        palette.setColor(QPalette::LinkVisited, QColor(theme.radar));
        palette.setColor(QPalette::Accent, QColor(theme.accent));
        palette.setColor(QPalette::ToolTipBase, QColor(theme.panel));
        palette.setColor(QPalette::ToolTipText, QColor(theme.text));
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            palette.setColor(QPalette::Disabled, role, QColor(theme.disabled));
        QFont font = workspace.font();
        font.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI"),
                          QStringLiteral("Noto Sans CJK SC"), QStringLiteral("sans-serif")});
        font.setPixelSize(13);
        qApp->setPalette(palette);
#ifdef Q_OS_WIN
        if (qApp->platformName() == "windows") {
            static auto *chrome = new WindowChrome(qApp);
            for (auto *window : QApplication::topLevelWidgets())
                if (window->isVisible()) chrome->updateFrame(window);
        }
#endif
        workspace.setFont(font);
        workspace.setStyleSheet(componentStyles(theme));
        workspace.setPalette(palette);
        for (auto *canvas : workspace.findChildren<QWidget *>()) {
            if (canvas->property("workspaceCanvas").toBool()) {
                canvas->setPalette(palette);
                canvas->update();
            }
        }
    }

private:
    static QString componentStyles(const ColorTokens &theme) {
        auto css = QStringLiteral(R"(
            QWidget { color: @text@; }
            QWidget#workspace, QWidget#configurationPage, QWidget#configurationViewport, QDialog {
                background: @bg@;
            }
            QFrame#navigation { background: @nav@; border-right: 1px solid @border@; }
            QFrame#topBar { background: @nav@; border-bottom: 1px solid @border@; }
            QFrame#workspaceTabStrip { background: @nav@; border-bottom: 1px solid @border@; }
            QFrame#workspaceOutput { background: @nav@; border-top: 1px solid @border@; }
            QFrame#workspaceStatusBar { background: @nav@; border-top: 1px solid @border@; }
            QFrame#workspaceStatusBar QLabel { font-size: 12px; }
            QFrame#surface, QWidget#detailContent, QWidget#detailViewport { background: @panel@; }
            QTabWidget::pane { background: @panel@; border-top: 1px solid @border@; }
            QLabel#productName { font-size: 16px; font-weight: 600; color: @text@; }
            QLabel#sectionTitle { font-size: 15px; font-weight: 650; }
            QLabel#outputTitle { font-size: 12px; font-weight: 650; }
            QLabel#navSection { color: @muted@; font-size: 12px; font-weight: 650; padding: 5px 12px; }
            QLabel#minor, QLabel[detailRole="name"] { color: @muted@; font-size: 12px; }
            QLabel[detailRole="value"], QLabel#linkStatus { font-weight: 600; }
            QLabel#linkStatus { color: @text@; border-left: 2px solid @success@; padding-left: 8px; }
            QLabel#linkStatus[warning="true"] { border-color: @warning@; }
            QLabel#errorLabel { color: @error@; }
            QTabBar::tab:selected {
                background: @selection@; border-color: @accent@;
            }
            QTabBar#workspaceTabs::tab {
                background: @nav@; border: 0; border-top: 2px solid transparent;
                border-right: 1px solid @border@; padding: 5px 10px; min-height: 18px;
            }
            QTabBar#workspaceTabs::tab:!selected { color: @muted@; }
            QTabBar#workspaceTabs::tab:selected { background: @panel@; border-top-color: @accent@; color: @text@; }
            QTabBar#workspaceTabs::tab:!selected:hover { background: @secondary@; }
            QToolButton#workspaceTabClose {
                color: @muted@; background: transparent; border: 0; border-radius: 3px; font-size: 16px;
            }
            QToolButton#workspaceTabClose:hover { color: @text@; background: @selection@; }
            QSplitter::handle { background: @bg@; }
            QSplitter::handle:hover { background: @accent@; }
            QHeaderView, QTableCornerButton::section { background: @secondary@; border: 0; }
            QAbstractScrollArea > QWidget#qt_scrollarea_corner { background: @bg@; }
            QGroupBox { border: 1px solid @border@; border-radius: 4px; margin-top: 12px; padding-top: 6px; }
            QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }
            QScrollArea { border: 0; background: transparent; }
            QTableView, QPlainTextEdit, QTextEdit, QTextBrowser, QListView, QTreeView {
                background: @panel@; alternate-background-color: @secondary@;
                border: 1px solid @border@; gridline-color: @border@;
                selection-background-color: @selection@; selection-color: @text@;
                color: @text@;
            }
            QPlainTextEdit#eventLog, QPlainTextEdit#observationReading,
            QPlainTextEdit#observationValidationReport {
                font-family: "Cascadia Mono", "Consolas", "Microsoft YaHei UI", monospace;
                font-size: 12px;
            }
            QPlainTextEdit#eventLog { background: @bg@; border: 0; }
            QHeaderView::section, QTabBar::tab {
                background: @secondary@; color: @text@; padding: 6px 8px;
                border: 0; border-bottom: 1px solid @border@;
            }
            QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox, QPushButton {
                background: @secondary@; color: @text@; border: 1px solid @border@;
                border-radius: 4px; padding: 4px 8px; min-height: 20px;
            }
            QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus,
            QPushButton:focus, QToolButton:focus { border-color: @accent@; }
            QComboBox { padding-right: 22px; }
            QComboBox::drop-down { border: none; width: 20px; }
            QSpinBox, QDoubleSpinBox { padding-right: 20px; }
            QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
                width: 18px; border: none; background: transparent;
            }
            QSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::up-button:hover,
            QDoubleSpinBox::down-button:hover { background: @selection@; }
            QComboBox::down-arrow, QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
                image: url(:/workbench/down.png); width: 10px; height: 6px;
            }
            QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
                image: url(:/workbench/up.png); width: 10px; height: 6px;
            }
            QComboBox QAbstractItemView, QMenu {
                color: @text@; background: @panel@; border: 1px solid @border@;
                selection-background-color: @selection@; selection-color: @text@;
            }
            QMenu::item:selected { background: @selection@; }
            QPushButton:checked { background: @selection@; }
            QPushButton:hover { background: @selection@; border-color: @accent@; }
            QPushButton:pressed { border-color: @radar@; }
            QPushButton:disabled, QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled,
            QDoubleSpinBox:disabled { background: @panel@; color: @disabled@; }
            QPushButton#startSimulator:enabled, QPushButton#openSetup:enabled,
            QPushButton#planRun:enabled, QPushButton#planConfirm:enabled,
            QPushButton#applyObservationCsv:enabled { background: #315FBD; border-color: #4873CA; color: #FFFFFF; }
            QPushButton#startSimulator:hover:enabled, QPushButton#openSetup:hover:enabled,
            QPushButton#planRun:hover:enabled, QPushButton#planConfirm:hover:enabled,
            QPushButton#applyObservationCsv:hover:enabled { background: #3568CE; }
            QToolButton#workspaceLayoutMenu, QToolButton#toggleRuntimeLog {
                background: transparent; border: 1px solid transparent; border-radius: 4px; padding: 3px 6px;
            }
            QToolButton#workspaceLayoutMenu:hover, QToolButton#toggleRuntimeLog:hover,
            QToolButton#toggleRuntimeLog:checked { background: @selection@; }
            QPushButton#workspaceQuickJump { color: @muted@; background: @panel@; padding: 3px 16px; }
            QPushButton#workspaceQuickJump:hover { color: @text@; border-color: @accent@; }
            QToolButton#workspaceHelp, QTabBar QToolButton { background: @nav@; border: 0; padding: 4px; }
            QToolButton#workspaceHelp:hover, QTabBar QToolButton:hover { background: @selection@; }
            QTableView::item:hover:!selected { background: @selection@; }
            QTableView::item:selected { background: @selection@; color: @text@; }
            QTableView::item:focus { border: 0; }
            QDialog#workspaceJumpDialog { border: 1px solid @accent@; }
            QListWidget#workspaceJumpResults::item { min-height: 24px; padding: 3px 8px; }
            QToolTip { background: @panel@; color: @text@; border: 1px solid @border@; }
            QScrollBar:vertical { background: @panel@; width: 9px; }
            QScrollBar:horizontal { background: @panel@; height: 9px; }
            QScrollBar::handle { background: @border@; min-height: 24px; min-width: 24px; border-radius: 3px; }
            QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
            QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
            QScrollBar::handle:hover { background: @muted@; }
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
