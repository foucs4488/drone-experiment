#pragma once

#include "services/csv_import_control.h"
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QStringConverter>
#include <QStringList>
#include <algorithm>

namespace radar::csv {

constexpr qsizetype kMaxColumns = 128;

class CsvReader {
public:
    explicit CsvReader(const QString &path, ImportControl *control, bool fingerprint = false)
        : control_(control), separator_(path.endsWith(".tsv", Qt::CaseInsensitive) ? u'\t' : u',') {
        const auto suffix = QFileInfo(path).suffix().toLower();
        if (suffix == "xls" || suffix == "xlsx" || suffix == "xlsm") {
            error = QStringLiteral("请从表格软件另存为 UTF-8 CSV 或 TSV，不能直接读取工作簿。");
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("无法打开文件。%1").arg(file.errorString());
            return;
        }
        fileBytes = file.size();
        if (fileBytes > kMaxBytes) {
            error = QStringLiteral("文件超过 64 MiB。");
            return;
        }
        QByteArray bytes;
        while (!file.atEnd() && bytes.size() <= kMaxBytes && !canceled()) {
            const auto chunk = file.read(256 * 1024);
            if (chunk.isEmpty()) break;
            bytes += chunk;
            if (control_) control_->progress = int(15 * bytes.size() / std::max<qint64>(1, file.size()));
        }
        if (canceled()) return;
        if (file.error() != QFileDevice::NoError || bytes.size() > kMaxBytes) {
            error = QStringLiteral("无法完整读取表格，或文件超过 64 MiB。");
            return;
        }
        fileBytes = bytes.size();
        if (fingerprint) sha256 = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
        hasBom = bytes.startsWith("\xEF\xBB\xBF");
        QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        text_ = decoder(bytes);
        if (decoder.hasError() || text_.contains(QChar::Null)) {
            rowLine = invalidTextLine(bytes);
            error = QStringLiteral("第 %1 行需要有效的 UTF-8 文本，且不能包含 NUL。").arg(rowLine);
        } else {
            validEncoding = true;
        }
    }

    bool next(QStringList &fields) {
        fields.clear();
        while (error.isEmpty() && cursor_ < text_.size() && !canceled()) {
            if (control_) control_->progress = 15 + int(65 * cursor_ / text_.size());
            const QChar first = text_.at(cursor_);
            if (first == u'\r' || first == u'\n') {
                newline();
                continue;
            }
            rowLine = line_;
            return readRow(fields);
        }
        return false;
    }

    bool canceled() {
        if (!control_ || !control_->canceled) return false;
        error = QStringLiteral("已取消导入。");
        return true;
    }

    QByteArray sha256;
    QString error;
    qsizetype rowLine = 1;
    qint64 fileBytes = 0;
    bool validEncoding = false;
    bool hasBom = false;

private:
    static qsizetype invalidTextLine(const QByteArray &bytes) {
        qsizetype line = 1;
        for (qsizetype start = 0; start < bytes.size(); ++line) {
            qsizetype end = start;
            while (end < bytes.size() && bytes.at(end) != '\r' && bytes.at(end) != '\n') ++end;
            QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
            const auto text = QString(decoder(QByteArrayView(bytes.constData() + start, end - start)));
            if (decoder.hasError() || text.contains(QChar::Null)) return line;
            if (end < bytes.size() && bytes.at(end) == '\r' &&
                end + 1 < bytes.size() && bytes.at(end + 1) == '\n') ++end;
            start = end + 1;
        }
        return 1;
    }

    void newline() {
        if (text_.at(cursor_++) == u'\r' && cursor_ < text_.size() &&
            text_.at(cursor_) == u'\n') {
            ++cursor_;
        }
        ++line_;
    }

    bool badRow() {
        error = QStringLiteral("第 %1 行表格格式错误，检查引号、分隔符或列数上限。").arg(rowLine);
        return false;
    }

    bool readRow(QStringList &fields) {
        for (;;) {
            if (fields.size() == kMaxColumns) {
                return badRow();
            }
            QString field;
            if (cursor_ < text_.size() && text_.at(cursor_) == u'"') {
                ++cursor_;
                bool closed = false;
                while (cursor_ < text_.size()) {
                    const QChar ch = text_.at(cursor_);
                    if (ch == u'"') {
                        ++cursor_;
                        if (cursor_ == text_.size() || text_.at(cursor_) != u'"') {
                            closed = true;
                            break;
                        }
                        field += u'"';
                        ++cursor_;
                    } else if (ch == u'\r' || ch == u'\n') {
                        field += u'\n';
                        newline();
                    } else {
                        field += ch;
                        ++cursor_;
                    }
                    if (field.size() > 65536) return badRow();
                }
                if (!closed) {
                    return badRow();
                }
            } else {
                const qsizetype start = cursor_;
                while (cursor_ < text_.size()) {
                    const QChar ch = text_.at(cursor_);
                    if (ch == separator_ || ch == u'\r' || ch == u'\n') {
                        break;
                    }
                    if (ch == u'"') {
                        return badRow();
                    }
                    ++cursor_;
                }
                if (cursor_ - start > 65536) return badRow();
                field = text_.mid(start, cursor_ - start);
            }
            fields.append(std::move(field));
            if (cursor_ == text_.size()) {
                return true;
            }
            const QChar delimiter = text_.at(cursor_);
            if (delimiter == u'\r' || delimiter == u'\n') {
                newline();
                return true;
            }
            if (delimiter != separator_) {
                return badRow();
            }
            ++cursor_;
        }
    }

    ImportControl *control_;
    const QChar separator_;
    QString text_;
    qsizetype cursor_ = 0;
    qsizetype line_ = 1;
};

} // namespace radar::csv
