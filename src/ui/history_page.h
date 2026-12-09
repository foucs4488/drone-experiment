#pragma once

#include "services/history_csv.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

namespace radar::ui {

class HistoryPage final : public QWidget {
    Q_OBJECT

public:
    explicit HistoryPage(QWidget *parent = nullptr);
    void openCsv(const QString &path);

private:
    void setupMapping(QVBoxLayout *layout);
    void showPreview(const history::CsvPreview &preview);
    void validateCsv();
    void applyImport();
    void setBusy(bool busy);
    void updateActions();
    void showTable(const QStringList &headers, const QVector<QStringList> &rows);

    std::array<QComboBox *, history::ColumnCount> mapping_{};
    QComboBox *time_ = nullptr;
    QComboBox *altitude_ = nullptr;
    QComboBox *speed_ = nullptr;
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
    history::ImportResult pending_;
    history::ImportResult active_;
    bool busy_ = false;
};

} // namespace radar::ui
