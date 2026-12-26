#pragma once

#include <QDir>
#include <QFileInfo>
#include <memory>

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

// Shared only by widgets in one window, on the GUI thread. Paths never enter
// the other page's dataset, an exported report or persistent preferences.
struct OpenInputs {
    SourceFile history, historyPreview, observations, observationPreview, plan;
    bool matches(const QString &path) const {
        return history.matches(path) || historyPreview.matches(path) ||
               observations.matches(path) || observationPreview.matches(path) || plan.matches(path);
    }
};
using InputFiles = std::shared_ptr<OpenInputs>;

} // namespace radar::csv
