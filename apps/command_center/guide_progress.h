#pragma once

#include "services/source_file.h"
#include <QMap>
#include <QWidget>

class QComboBox;
class QDialog;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace radar::app {

// One in-memory worksheet per window. Only explicit saves write user notes.
class GuideProgress final : public QWidget {
public:
    GuideProgress(QDialog *guide, QListWidget *topics, QLabel *status, csv::InputFiles inputs);
    void chooseFile(bool save);
    static bool allowExit(QDialog *guide);

private:
    struct Entry {
        int state = 0;
        QString note;
        QString system;
        QString updated;
    };
    void updateEntry();
    void selectCase(const QListWidgetItem *item);
    void refreshSummary();
    bool saveTo(const QString &path);
    bool openFrom(const QString &path);

    QDialog *guide_;
    QLabel *status_;
    csv::InputFiles inputs_;
    QMap<QString, Entry> entries_;
    QMap<QString, QListWidgetItem *> topics_;
    QString current_;
    QLabel *summary_;
    QComboBox *verdict_;
    QLineEdit *notes_;
};

} // namespace radar::app
