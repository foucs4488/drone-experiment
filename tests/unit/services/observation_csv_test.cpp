#include "services/observation_dataset.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>
#include <cstdlib>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    using namespace radar::observation;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto path = dir.filePath("strict.csv");
    const QByteArray basic = "timestamp_ms,track_id,distance_m,azimuth_deg,speed_mps";
    const auto load = [&](const QByteArray &bytes) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) std::abort();
        file.close();
        return validateCsv(path);
    };

    const auto valid = load("\xEF\xBB\xBF" + basic + ",heading_deg,quality\r\n"
        "1735689600500,65535,25,359.99,3,,93\r\n"
        "1735689600000,\"0\",0,0,0,15,0\r\n"
        "1735689600000,65535,50,270,3,359.9,90\r\n");
    CHECK(valid.candidate && valid.encoding == "UTF-8 BOM" && valid.reordered && valid.passed == 3);
    CHECK(valid.previewLines == QVector<qsizetype>({2,3,4}));
    CHECK(valid.candidate->source == Source::UserCsv && valid.candidate->clock == Clock::UnixUtcMilliseconds);
    CHECK(valid.candidate->snapshots.size() == 2 && valid.candidate->uniqueTracks == 2);
    const auto &records = valid.candidate->observations;
    CHECK(records.at(0).trackId == 0 && records.at(0).sourceLine == 3);
    CHECK(records.at(0).value(Quality) == 0 && !records.at(0).value(Latitude));
    CHECK(records.at(2).sourceLine == 2 && !records.at(2).value(Heading));

    const QList<QByteArray> invalidHeaders{
        "", "timestamp_ms,track_id,distance_m,azimuth_deg\n",
        basic + ",track_id\n", basic + ",unknown\n", basic + ",heading_deg,heading_deg\n"
    };
    for (const auto &content : invalidHeaders) {
        const auto result = load(content);
        CHECK(!result.candidate && !result.error.isEmpty());
    }
    CHECK(!load(basic + '\n').candidate);
    const QList<QByteArray> invalidRows{
        ",1,10,0,1", "253402300800000,1,10,0,1", "123,65536,10,0,1",
        "123,-1,10,0,1", "123,1,-1,0,1", "123,1,NaN,0,1", "123,1,Infinity,0,1",
        "123,1,10,360,1", "123,1,10,0,-1", "123,1,10,0,", "123,1,10,0",
        "123,1,10,0,\"1\"oops", "123,1,10,0,\"unterminated", "123,1,10,0,\xFF"
    };
    for (const auto &row : invalidRows) {
        const auto result = load(basic + '\n' + row + '\n');
        CHECK(!result.candidate);
        CHECK(result.error.contains("2") || (!result.issues.isEmpty() && result.issues.first().line == 2));
    }
    CHECK(!load(basic + ",target_type\n123,1,10,0,1,6\n").candidate);
    CHECK(!load(basic + ",lost_count\n123,1,10,0,1,256\n").candidate);
    CHECK(!load(basic + ",quality\n123,1,10,0,1,100.5\n").candidate);
    CHECK(!load(basic + ",latitude_deg\n123,1,10,0,1,40\n").candidate);
    CHECK(!load(basic + ",longitude_deg,latitude_deg\n123,1,10,0,1,40,91\n").candidate);
    CHECK(!load(basic + ",raw_azimuth_deg\n123,1,10,0,1,360\n").candidate);
    CHECK(!load(basic + QByteArray(",x").repeated(125) + "\n").candidate);
    CHECK(!load(basic + "\n123,1,10,0,\"" + QByteArray(65537, '1') + "\"\n").candidate);
    auto duplicates = load(basic + "\n124,1,10,0,1\n123,1,10,0,1\n124,1,10,0,1\n");
    CHECK(!duplicates.candidate && duplicates.passed == 2 && duplicates.rejected == 1);
    CHECK(duplicates.issues.first().line == 4 && duplicates.reordered);
    CHECK(valid.candidate->observations.size() == 3);

    QFile tsv(dir.filePath("custom.TSV"));
    const auto readTab = [&](QByteArray rows) {
        if (!tsv.open(QIODevice::WriteOnly)) std::abort();
        tsv.write(QByteArray(basic).replace(',', '\t') + "\r\n" + rows);
        tsv.close();
        return validateCsv(tsv.fileName());
    };
    const auto tab = readTab("1000\t1\t2\t3\t4\n1001\t2\t5\t6\t7\n");
    CHECK(tab.candidate && tab.candidate->inputFormat == "TSV" && tab.largestSnapshot == 1);
    CHECK(tab.candidate->inputSha256.size() == 64 && tab.uniqueTracks == 2);
    CHECK(!readTab("1\t1\t2\t3\t4\n1\t1\t5\t6\t7\n").candidate);
    CHECK(!readTab("1,1,2,3,4\n").candidate);
    CHECK(!readTab("1\t1\t2\t3\t\n").candidate);
    CHECK(!readTab("1\t1\t2\t3\t\"4\t5\"\n").candidate);
    CHECK(!load(QByteArray(basic).replace(',', '\t') + "\n1\t1\t2\t3\t4\n").candidate);

    radar::csv::ImportControl canceled;
    canceled.canceled = true;
    CHECK(!validateCsv(path, &canceled).candidate);
    QFile oversized(path);
    CHECK(oversized.open(QIODevice::WriteOnly));
    CHECK(oversized.resize(radar::csv::kMaxBytes + 1));
    oversized.close();
    CHECK(!validateCsv(path).candidate);
    CHECK(oversized.open(QIODevice::WriteOnly | QIODevice::Truncate));
    {
        QTextStream out(&oversized);
        out << basic << '\n';
        for (qsizetype i = 0; i <= radar::csv::kMaxRows; ++i) out << i << ",1,10,2,3\n";
    }
    oversized.close();
    const auto overRows = validateCsv(path);
    CHECK(!overRows.candidate && overRows.total == 500001 && overRows.issues.last().line == 500002);

    const auto sim = builtInDataset();
    CHECK(sim->clock == Clock::VirtualMilliseconds && sim->source == Source::BuiltInSimulation);
    CHECK(!sim->snapshots.isEmpty() && sim->uniqueTracks == 8 && sim->snapshots.first().timestampMs == 0);
    CHECK(sim->observations.size() == builtInDataset()->observations.size());
    std::cout << "CSV validation, physical lines, limits, duplicate rejection and time domains passed\n";
    return 0;
}
