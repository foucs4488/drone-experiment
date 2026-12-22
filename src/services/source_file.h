#pragma once

#include <QDir>
#include <QFileInfo>

namespace radar::csv {

// Remember both paths at import time. The source may later be deleted or
// reached through a symlink. Neither path belongs in an exported report.
struct SourceFile {
    QString absolute;
    QString canonical;

    static SourceFile fromPath(const QString &path) {
        if (path.isEmpty() || path.startsWith(":/")) return {};
        const QFileInfo file(path);
        return {QDir::cleanPath(file.absoluteFilePath()), file.canonicalFilePath()};
    }

    bool matches(const QString &path) const {
        if (absolute.isEmpty()) return false;
        const auto destination = fromPath(path);
        const auto same = [&](const QString &name) {
            if (name.isEmpty()) return false;
#ifdef Q_OS_WIN
            constexpr auto sensitivity = Qt::CaseInsensitive;
#else
            constexpr auto sensitivity = Qt::CaseSensitive;
#endif
            return name.compare(absolute, sensitivity) == 0 ||
                   name.compare(canonical, sensitivity) == 0;
        };
        return same(destination.absolute) || same(destination.canonical) ||
               QFileInfo(absolute) == QFileInfo(path);
    }
};

} // namespace radar::csv
