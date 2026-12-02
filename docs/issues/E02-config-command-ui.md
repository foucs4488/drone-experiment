# [E02] 配置命令 API 与待机命令最小 UI 闭环

- 负责人：E
- 来源：Issue #9 的剩余配置 API 依赖
- 分支：`feature/E/E02-config-command-ui`

## 目标

完成“待机命令从 Qt 配置界面提交，到正确显示 ACK 或超时结果”的最小闭环。E 不编码协议字节，B API 确认前使用可测试的模拟服务。

## 任务

- [x] 定义类型化配置命令、命令状态和结果更新契约。
- [x] 实现不依赖 B 的配置控制器和模拟命令服务。
- [x] 实现待机命令配置窗口及操作历史。
- [x] 使用 TDD 覆盖 ACK 0/1/-1、重复提交、超时、结果未确认和非法状态。
- [x] B 确认接口后实现 `RadarService` 适配器。
- [x] 将配置目标接入根 CMake 并执行全量 CTest。

## 验收

- [x] 控件不直接创建或解析协议 `QByteArray`。
- [x] ACK 0 只显示“雷达已收到”，不显示成功。
- [x] ACK 1 显示成功，ACK -1 显示失败。
- [x] 未收到任何 ACK 显示超时；收到 ACK 0 但无最终结果显示“执行结果未确认”。
- [x] 重复点击不会产生第二个在途命令。
- [x] 未确认的 IP、频点、杂波、误差补偿、位置配置等控件不可发送。
- [x] 操作历史包含时间、命令、请求 ID、尝试次数、ACK 和最终状态。
- [x] 单元测试和全量 CTest 实际通过，并登记证据。

## B 接口依赖

- [x] B-E 已确认 `RadarCommandClient`、`sendStandby()`、`CommandSubmission`、`CommandResult` 和状态语义。
- [x] 已确认 GUI 线程、排队信号、绑定代数解绑和 `radar_config_ui` 目标名。
- [x] B 已实现公开头文件、命令入口、结果信号、自动测试和 `radar_config_fixture`，并已通过 PR #30 进入 `develop`。
- [x] `radar_config_ui` 已接入根 CMake，并完成六种真实本机 UDP 场景联调。
