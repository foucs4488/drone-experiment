#include "config_panel.h"

#include "config_command.h"
#include "config_controller.h"

#include <QDateTime>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace radar::config {

namespace {

QString stateText(ConfigCommandState state) {
    switch (state) {
    case ConfigCommandState::Sending:
        return QStringLiteral("发送中");
    case ConfigCommandState::ReceivedByRadar:
        return QStringLiteral("雷达已收到");
    case ConfigCommandState::Succeeded:
        return QStringLiteral("执行成功");
    case ConfigCommandState::Failed:
        return QStringLiteral("执行失败");
    case ConfigCommandState::ResultUnconfirmed:
        return QStringLiteral("已收到，执行结果未确认");
    case ConfigCommandState::Timeout:
        return QStringLiteral("未收到雷达应答");
    case ConfigCommandState::TransportError:
        return QStringLiteral("发送错误");
    case ConfigCommandState::Busy:
        return QStringLiteral("等待上一条命令完成");
    case ConfigCommandState::Cancelled:
        return QStringLiteral("本地等待已取消");
    }
    return QStringLiteral("未知状态");
}

QString rejectionText(SubmitRejection rejection) {
    switch (rejection) {
    case SubmitRejection::None:
        return QStringLiteral("无错误");
    case SubmitRejection::Busy:
        return QStringLiteral("已有命令正在处理");
    case SubmitRejection::ServiceUnavailable:
        return QStringLiteral("通信服务不可用");
    case SubmitRejection::QueueError:
        return QStringLiteral("请求投递失败");
    }
    return QStringLiteral("未知提交错误");
}

QString commandText(ConfigCommandType command) {
    switch (command) {
    case ConfigCommandType::Standby:
        return QStringLiteral("待机");
    case ConfigCommandType::Search:
        return QStringLiteral("搜索");
    }
    return QStringLiteral("未知命令");
}

QPushButton *addDisabledControl(QGridLayout *layout, int row, int column,
                                const QString &text, const QString &objectName) {
    auto *button = new QPushButton(text);
    button->setObjectName(objectName);
    button->setEnabled(false);
    button->setToolTip(QStringLiteral("协议或接口尚未确认"));
    layout->addWidget(button, row, column);
    return button;
}

} // namespace

ConfigPanel::ConfigPanel(ConfigController *controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    modeLabel_ = new QLabel(QStringLiteral("模拟模式：未连接真实通信服务"), this);
    modeLabel_->setObjectName(QStringLiteral("simulationBanner"));
    layout->addWidget(modeLabel_);

    statusLabel_ = new QLabel(QStringLiteral("未发送"), this);
    statusLabel_->setObjectName(QStringLiteral("statusLabel"));
    layout->addWidget(statusLabel_);

    auto *controlLayout = new QGridLayout;
    standbyButton_ = new QPushButton(QStringLiteral("待机"), this);
    standbyButton_->setObjectName(QStringLiteral("standbyButton"));
    controlLayout->addWidget(standbyButton_, 0, 0);
    searchButton_ = new QPushButton(QStringLiteral("搜索"), this);
    searchButton_->setObjectName(QStringLiteral("searchButton"));
    controlLayout->addWidget(searchButton_, 0, 1);
    addDisabledControl(controlLayout, 0, 2, QStringLiteral("跟踪 / 取消跟踪"),
                       QStringLiteral("trackButton"));
    addDisabledControl(controlLayout, 0, 3, QStringLiteral("展开 / 撤收"),
                       QStringLiteral("deployButton"));
    addDisabledControl(controlLayout, 1, 0, QStringLiteral("位置配置"),
                       QStringLiteral("positionButton"));
    addDisabledControl(controlLayout, 1, 1, QStringLiteral("IP 配置"),
                       QStringLiteral("ipButton"));
    addDisabledControl(controlLayout, 1, 2, QStringLiteral("频点配置"),
                       QStringLiteral("frequencyButton"));
    addDisabledControl(controlLayout, 1, 3, QStringLiteral("杂波 / 误差补偿"),
                       QStringLiteral("compensationButton"));
    layout->addLayout(controlLayout);

    errorLabel_ = new QLabel(this);
    errorLabel_->setObjectName(QStringLiteral("errorLabel"));
    errorLabel_->setTextFormat(Qt::PlainText);
    errorLabel_->setWordWrap(true);
    layout->addWidget(errorLabel_);

    historyTable_ = new QTableWidget(0, 7, this);
    historyTable_->setObjectName(QStringLiteral("historyTable"));
    historyTable_->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("命令"),
         QStringLiteral("请求"), QStringLiteral("状态"),
         QStringLiteral("ACK"), QStringLiteral("重发"),
         QStringLiteral("说明")});
    historyTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    historyTable_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    historyTable_->verticalHeader()->hide();
    historyTable_->setAlternatingRowColors(true);
    historyTable_->setShowGrid(false);
    historyTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    historyTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(historyTable_, 1);

    connect(standbyButton_, &QPushButton::clicked,
            controller_, &ConfigController::requestStandby);
    connect(searchButton_, &QPushButton::clicked, controller_, &ConfigController::requestSearch);
    connect(controller_, &ConfigController::stateChanged,
            this, &ConfigPanel::applyState);
    connect(controller_, &ConfigController::busyChanged, this, &ConfigPanel::updateControls);
    connect(controller_, &ConfigController::capabilitiesChanged, this, &ConfigPanel::updateControls);
    connect(controller_, &ConfigController::submissionRejected,
            this, &ConfigPanel::showRejection);
    connect(controller_, &ConfigController::historyChanged,
            this, &ConfigPanel::rebuildHistory);
    updateControls();
}

ConfigPanel::~ConfigPanel() {
    if (controller_) {
        controller_->detach();
    }
}

void ConfigPanel::showUdpSimulationMode() {
    modeLabel_->setText(QStringLiteral("本机 UDP 仿真"));
}

void ConfigPanel::applyState(ConfigCommandState state, const QString &message) {
    statusLabel_->setText(stateText(state));
    errorLabel_->setText(message);
}

void ConfigPanel::rebuildHistory() {
    const auto history = controller_->history();
    historyTable_->setRowCount(history.size());
    for (int row = 0; row < history.size(); ++row) {
        const auto &record = history.at(row);
        const auto time = QDateTime::fromMSecsSinceEpoch(record.submittedAtMs)
                              .toLocalTime()
                              .toString(QStringLiteral("HH:mm:ss"));
        historyTable_->setItem(row, 0, new QTableWidgetItem(time));
        historyTable_->setItem(row, 1,
            new QTableWidgetItem(commandText(record.command)));
        historyTable_->setItem(row, 2,
            new QTableWidgetItem(QString::number(record.requestId)));
        historyTable_->setItem(row, 3,
            new QTableWidgetItem(stateText(record.state)));
        historyTable_->setItem(row, 4,
            new QTableWidgetItem(record.ackValue
                ? QString::number(*record.ackValue) : QStringLiteral("—")));
        historyTable_->setItem(row, 5,
            new QTableWidgetItem(QString::number(record.retryCount)));
        auto *description = new QTableWidgetItem(record.error);
        description->setToolTip(record.error);
        historyTable_->setItem(row, 6, description);
    }
}

void ConfigPanel::showRejection(SubmitRejection rejection, const QString &error) {
    statusLabel_->setText(rejectionText(rejection));
    errorLabel_->setText(error);
    updateControls();
}

void ConfigPanel::updateControls() {
    standbyButton_->setEnabled(!controller_->busy());
    searchButton_->setEnabled(!controller_->busy() && controller_->supportsSearch());
    searchButton_->setToolTip(controller_->supportsSearch() ? QString() : QStringLiteral("此联调服务未启用搜索"));
}

} // namespace radar::config
