#pragma once

#include "history_csv.h"
#include <utility>

namespace radar::history {

QString exportReport(const QString &path, const ImportResult &dataset, const QString &trackId,
                     bool statistics, ImportControl *control = nullptr, const QString &category = {},
                     std::optional<std::pair<qint64, qint64>> interval = std::nullopt);

} // namespace radar::history
