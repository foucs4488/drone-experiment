#pragma once

#include "history_playback.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QProgressBar;
class QLineEdit;
class QStackedWidget;
class QFutureWatcherBase;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

namespace radar::ui {

class HistoryPage final : public QWidget {
    Q_OBJECT

public:
    explicit HistoryPage(QWidget *parent = nullptr);
    ~HistoryPage() override;
    void suspendPlayback();
    void openCsv(const QString &path);
    void exportTo(const QString &path, bool statistics);

private:
    void setupMapping(QVBoxLayout *layout);
    void showPreview(const history::CsvPreview &preview);
    void validateCsv();
    void showValidation();
    void applyImport();
    void exportCurrent(bool statistics);
    void setBusy(bool busy);
    void updateActions();
    void showTable(const QStringList &headers, const QVector<QStringList> &rows);

    std::array<QComboBox *, history::ColumnCount> mapping_{};
    QComboBox *time_ = nullptr;
    QComboBox *altitude_ = nullptr;
    QComboBox *speed_ = nullptr;
    QComboBox *coordinates_ = nullptr;
    QComboBox *distance_ = nullptr;
    QComboBox *provenance_ = nullptr;
    QLineEdit *origin_ = nullptr;
    std::array<QLabel *, history::ColumnCount> fieldLabels_{};
    QProgressBar *progress_ = nullptr;
    QPushButton *cancel_ = nullptr;
    QPushButton *clear_ = nullptr;
    QPushButton *returnPlayback_ = nullptr;
    QPushButton *exportRows_ = nullptr;
    QPushButton *exportStats_ = nullptr;
    QPushButton *example_ = nullptr;
    QPushButton *leica_ = nullptr;
    QPushButton *crossing_ = nullptr;
    QStackedWidget *panels_ = nullptr;
    QWidget *importer_ = nullptr;
    HistoryPlayback *playback_ = nullptr;
    QLabel *fileLabel_ = nullptr;
    QLabel *activeLabel_ = nullptr;
    QLabel *status_ = nullptr;
    QPlainTextEdit *issues_ = nullptr;
    QTableWidget *preview_ = nullptr;
    QPushButton *open_ = nullptr;
    QPushButton *validate_ = nullptr;
    QPushButton *apply_ = nullptr;
    QString source_;
    QStringList headers_;
    PlaybackData pending_;
    std::shared_ptr<history::ImportControl> control_;
    QFutureWatcherBase *job_ = nullptr;
    bool active_ = false;
    bool busy_ = false;
};

} // namespace radar::ui
