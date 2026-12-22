#include "decision/course_plan.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    using namespace radar::course;
    using namespace radar::observation;
    QCoreApplication app(argc, argv);
    CHECK(app.arguments().size() == 2);
    const QDir samples(app.arguments().at(1));
    QTemporaryDir work;
    CHECK(work.isValid());
    const auto input = work.filePath("case.csv");
    CHECK(QFile::copy(samples.filePath("course-check.csv"), input));
    const auto check = validateCsv(input);
    CHECK(check.candidate && check.passed == 3 && !check.rejected);
    const auto &data = *check.candidate;
    CHECK(data.snapshots.size() == 2 && data.uniqueTracks == 2 && data.source == Source::UserCsvImport);
    std::atomic_bool cancel{false};
    const auto first = evaluate(data, 0, {}, cancel);
    CHECK(valid(first, data, 0) && first.rows.size() == 2);
    CHECK(first.rows.first().id == 1001 && !first.rows.first().closing);
    CHECK(std::abs(first.rows.first().score() - 27.5) < 1e-8);
    CHECK(first.rows.last().id == 1002 && std::abs(first.rows.last().score() - 43./3) < 1e-8);
    CHECK(!valid(first, data, 1) && !valid(first, *builtInDataset(), 0));
    auto second = evaluate(data, 1, {}, cancel);
    CHECK(valid(second, data, 1) && second.rows.size() == 1);
    CHECK(second.rows.first().id == 1001 && second.rows.first().closing == 12);
    CHECK(second.rows.first().trendPoints == 21 && std::abs(second.rows.first().score() - 48.68) < 1e-8);
    CHECK(move(second, 0, 2) && valid(second, data, 1));
    const auto invalid = validateCsv(samples.filePath("course-invalid-duplicate.csv"));
    CHECK(!invalid.candidate && invalid.rejected == 1 && invalid.issues.first().line == 5);
    CHECK(valid(second, data, 1));
    const auto result = work.filePath("result.json");
    CHECK(save(result, data, 1, second, {"test"}, cancel).isEmpty());
    QFile json(result);
    CHECK(json.open(QIODevice::ReadOnly));
    const auto bytes = json.readAll();
    const auto report = QJsonDocument::fromJson(bytes).object();
    const auto targets = report.value("targets").toArray();
    CHECK(report.value("confirmed").toBool() && report.value("frame").toInt() == 2);
    CHECK(targets.size() == 1 && targets.first().toObject().value("group").toInt() == 2);
    CHECK(targets.first().toObject().value("source_line").toInt() == 4);
    CHECK(!bytes.contains(work.path().toUtf8()));
    json.close();
    CHECK(!save(input, data, 1, second, {}, cancel).isEmpty());
    CHECK(validateCsv(input).passed == 3);
    cancel = true;
    CHECK(!save(result, data, 1, second, {}, cancel).isEmpty());
    CHECK(json.open(QIODevice::ReadOnly) && json.readAll() == bytes);
    const auto full = validateCsv(samples.filePath("track-observation-template.csv"));
    CHECK(full.candidate && full.passed == 3 && full.reordered && full.uniqueTracks == 2);
    std::cout << "Verified five-column example, duplicate, template, scoring, grouping and atomic output\n";
    return 0;
}
