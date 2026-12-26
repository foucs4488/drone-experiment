#include "decision/course_plan.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

namespace {
bool write(const QString &path, const QByteArray &input) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(input) == input.size() && file.flush();
}
}

int main(int argc, char **argv) {
    using namespace radar::course;
    using namespace radar::observation;
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    CHECK(app.arguments().size() == 2 && temp.isValid());
    const QDir samples(app.arguments().at(1));
    const auto original = samples.filePath("course-check.csv");
    const auto csv = validateCsv(original).candidate;
    const auto tsv = validateCsv(samples.filePath("course-check.tsv")).candidate;
    const auto full = validateCsv(samples.filePath("track-observation-template.csv")).candidate;
    const auto scene = builtInDataset(1, 79, 17);
    CHECK(csv && tsv && full && scene);
    const auto copy = temp.filePath("随身样例.csv");
    CHECK(QFile::copy(original, copy));
    const auto reimport = validateCsv(copy).candidate;
    CHECK(reimport && reimport->id != csv->id);
    const auto saved = temp.filePath("第 2 帧.JSON");
    const auto bad = temp.filePath("bad.json");
    std::atomic_bool cancel{false};
    Settings settings;
    settings.capacity = 1;
    settings.scoring = ScoreMethod::Topsis;
    settings.regression = true;
    settings.normalizeSingle = true;
    settings.windowMs = 500;
    settings.grouping = GroupMethod::Medoids;
    settings.spatialWeight = .77;
    settings.cut2 = 63;
    for (auto source : {csv, tsv, full, scene}) {
        auto plan = evaluate(*source, 1, settings, cancel);
        CHECK(valid(plan, *source, 1) && move(plan, 0, plan.groups));
        CHECK(save(saved, *source, 1, plan, {"a previous session"}, cancel).isEmpty());
        auto restored = reopen(saved, *source, cancel);
        CHECK(valid(restored, *source, 1) && restored.rows.first().group == plan.groups);
        CHECK(restored.settings.scoring == settings.scoring && restored.settings.grouping == settings.grouping);
        CHECK(restored.settings.spatialWeight == .77 && restored.settings.windowMs == 500);
        CHECK(restored.settings.normalizeSingle && restored.settings.regression && restored.settings.cut2 == 63);
        CHECK(restored.rows.first().score() == plan.rows.first().score());
        if (source == csv) {
            CHECK(!reopen(saved, *tsv, cancel).error.isEmpty());
            CHECK(valid(reopen(saved, *reimport, cancel), *reimport, 1));
        }
        if (source == scene) CHECK(!reopen(saved, *builtInDataset(1, 80, 17), cancel).error.isEmpty());
        CHECK(!reopen(saved, source == scene ? *tsv : *scene, cancel).error.isEmpty());
    }
    const auto first = evaluate(*csv, 0, settings, cancel);
    CHECK(valid(first, *csv, 0) && first.groups == 3);
    CHECK(save(saved, *csv, 0, first, {}, cancel).isEmpty());
    CHECK(!save(temp.filePath("wrong.xlsx"), *csv, 0, first, {}, cancel).isEmpty());
    QFile input(saved);
    CHECK(input.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(input.readAll()).object();
    const auto rejected = [&](const QJsonObject &changed) {
        if (!write(bad, QJsonDocument(changed).toJson())) return false;
        const auto result = reopen(bad, *csv, cancel);
        return !result.error.isEmpty() && result.rows.isEmpty();
    };
    for (const char *key : {"schema","confirmed","source","clock","input_format","input_sha256","timestamp_ms",
              "frame","regression","normalize_single","cuts","group_count","capacity","window_ms","weights",
              "references_m_mps_mps","spatial_weight","scoring","grouping","targets"}) {
        auto changed = doc;
        changed.remove(key);
        CHECK(rejected(changed));
    }
    const QJsonObject invalid{{"schema","unknown"}, {"frame",-2147483648.}, {"window_ms",1.3},
        {"capacity","1"},{"cuts",QJsonArray{10,10,90}},{"spatial_weight",.777},{"grouping","unknown"}};
    for (auto it = invalid.begin(); it != invalid.end(); ++it) {
        auto changed = doc;
        changed[it.key()] = it.value();
        CHECK(rejected(changed));
    }
    auto fractional = doc;
    fractional["frame"] = 1.1;
    CHECK(rejected(fractional));
    for (const char *key : {"track_id","rank","source_line","weighted","rules","topsis","score","band","samples",
                           "distance_m","speed_mps","closing_mps","trend_points","group"}) {
        auto changed = doc;
        auto rows = doc.value("targets").toArray();
        auto target = rows.at(1).toObject();
        target[key] = QString::fromLatin1(key) == "group" ? rows.first().toObject()["group"].toInt() : -12345;
        rows[1] = target;
        changed["targets"] = rows;
        CHECK(rejected(changed));
    }
    CHECK(write(bad, "{") && !reopen(bad, *csv, cancel).error.isEmpty());
    CHECK(!reopen(temp.filePath("missing.json"), *csv, cancel).error.isEmpty());
    CHECK(!reopen(original, *csv, cancel).error.isEmpty());
    cancel = true;
    CHECK(reopen(saved, *csv, cancel).rows.isEmpty());
    std::cout << "PASS draft replay, source, parameters, projections, groups, invalid input and cancellation\n";
}
