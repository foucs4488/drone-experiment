#include "command_center_window.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUdpSocket>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "Line " << __LINE__ << ": " #x "\n"; return 1; } } while (false)

namespace {
void chooseAnswer(QMessageBox::ButtonRole role) {
    QTimer::singleShot(0, [role] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box) return;
        for (auto *button : box->buttons()) {
            if (box->buttonRole(button) == role) {
                button->click();
                return;
            }
        }
        box->reject();
    });
}
}

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    app.setApplicationVersion(RADAR_VERSION);
    app.setStyle("Fusion");
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QUdpSocket a, b;
    CHECK(a.bind(QHostAddress::LocalHost, 0) && b.bind(QHostAddress::LocalHost, 0));
    const auto center = a.localPort(), radar = b.localPort();
    a.close();
    b.close();
    radar::app::CommandCenterWindow window(center, radar);
    window.show();
    auto *help = window.findChild<QToolButton *>("workspaceHelp");
    CHECK(help);
    help->click();
    auto *guide = window.findChild<QDialog *>("workspaceGuide");
    auto *input = window.findChild<QLineEdit *>("guideSearch");
    auto *summary = window.findChild<QLabel *>("guideProgressSummary");
    auto *notes = window.findChild<QLineEdit *>("guideNote");
    auto *verdict = window.findChild<QComboBox *>("guideVerdict");
    auto *save = window.findChild<QPushButton *>("guideSaveProgress");
    auto *open = window.findChild<QPushButton *>("guideLoadProgress");
    auto *status = window.findChild<QLabel *>("guideStatus");
    CHECK(guide && !guide->isModal() && !QApplication::activeModalWidget());
    CHECK(input && summary && notes && verdict && save && open && status);
    CHECK(!verdict->isEnabled() && !guide->isWindowModified());
    input->setText("FILE-01");
    CHECK(verdict->isEnabled() && verdict->currentText() == "未测试" && notes->text().isEmpty());
    verdict->setCurrentIndex(2);
    notes->setText("测试用的说明，不是实际故障");
    CHECK(guide->isWindowModified() && summary->text().contains("失败 1"));
    guide->reject();
    help->click();
    CHECK(notes->text().contains("说明"));
    input->setText("PLAN-07");
    CHECK(notes->text().isEmpty() && verdict->currentText() == "未测试");
    verdict->setCurrentIndex(3);
    notes->setText("测试副本，等待载入原表");
    CHECK(summary->text().contains("受阻 1"));
    const auto choose = [&](QPushButton *command, const QString &name, bool replace = false) {
        command->click();
        QApplication::processEvents();
        for (auto *dialog : guide->findChildren<QFileDialog *>("guideProgressFile")) {
            if (!dialog->isVisible()) continue;
            if (name.isEmpty()) { dialog->reject(); return true; }
            dialog->setDirectory(temp.path());
            auto *edit = dialog->findChild<QLineEdit *>("fileNameEdit");
            if (!edit) return false;
            edit->setText(name);
            QApplication::processEvents();
            if (dialog->selectedFiles() != QStringList{temp.filePath(name)}) return false;
            if (replace) chooseAnswer(QMessageBox::DestructiveRole);
            return QMetaObject::invokeMethod(dialog, "accept");
        }
        return false;
    };
    CHECK(choose(save, {}) && guide->isWindowModified());
    const auto name = QStringLiteral("复测.radartest");
    CHECK(choose(save, name) && !guide->isWindowModified());
    QFile file(temp.filePath(name));
    CHECK(file.open(QIODevice::ReadOnly));
    const auto data = file.readAll();
    file.close();
    const auto doc = QJsonDocument::fromJson(data).object();
    const auto cases = doc["cases"].toObject();
    CHECK(cases.size() >= 43 && !data.contains(temp.path().toUtf8()));
    CHECK(cases["FILE-01"].toObject()["result"] == "失败");
    CHECK(cases["PLAN-07"].toObject()["result"] == "受阻");
    CHECK(cases["APP-01"].toObject()["result"] == "未测试");
    input->setText("FILE-01");
    verdict->setCurrentIndex(1);
    notes->setText("本次未保存的内容");
    const auto rejectFile = [&](QByteArray bytes) {
        QFile bad(temp.filePath("bad.radartest"));
        if (!bad.open(QIODevice::WriteOnly) || bad.write(bytes) != bytes.size()) return false;
        bad.close();
        return choose(open, "bad.radartest") && status->text().contains("保留") &&
               guide->isWindowModified() && verdict->currentText() == "通过" && notes->text().contains("未保存");
    };
    CHECK(rejectFile("{broken"));
    CHECK(rejectFile(QByteArray(256 * 1024 + 1, 'x')));
    auto badDoc = doc;
    badDoc["version"] = "0.0.0";
    CHECK(rejectFile(QJsonDocument(badDoc).toJson()));
    auto badCases = cases;
    badCases.remove("APP-01");
    badDoc = doc;
    badDoc["cases"] = badCases;
    CHECK(rejectFile(QJsonDocument(badDoc).toJson()));
    badCases["APP-01"] = QJsonObject{{"result","unknown"},{"note",""},{"system",""},{"updated_utc",""}};
    badDoc["cases"] = badCases;
    CHECK(rejectFile(QJsonDocument(badDoc).toJson()));
    CHECK(choose(open, name, true));
    CHECK(!guide->isWindowModified() && verdict->currentText() == "失败" && notes->text().contains("说明"));
    input->setText("PLAN-07");
    CHECK(verdict->currentText() == "受阻" && notes->text().contains("等待载入"));
    input->setText("APP-01");
    CHECK(verdict->currentText() == "未测试" && notes->text().isEmpty());
    notes->setText("示例备注，未执行此项");
    guide->reject();
    chooseAnswer(QMessageBox::RejectRole);
    CHECK(!window.close() && window.isVisible() && guide->isVisible());
    CHECK(guide->isWindowModified() && notes->text().contains("未执行"));
    chooseAnswer(QMessageBox::DestructiveRole);
    CHECK(window.close() && !guide->isVisible());
    std::cout << "PASS modeless test guide, isolated results, round trip, malformed files and close guard\n";
    return 0;
}
