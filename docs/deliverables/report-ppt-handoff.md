# v1.1.0 报告和答辩技术交接

## 演示范围

C++17、Qt 6.12.0 Widgets、CMake/Ninja。实时工作台继续提供状态监看、航迹与详情、内置模拟、配置交互和本机 UDP。新增历史页独立承载 CSV 的预览、字段映射、进度、校验和回放。旧课程实验、分工记录和 A2 评分标记留档，v1.1.0 的新算法为离线轨迹位置与速度估计。

- [系统图及数据流](../architecture.md#v110-数据流)
- [使用说明和流程](../user-guide.md#v110-数据导入和历史回放)
- [iEye V1.00.07 实现映射](../protocol/protocol-mapping.md)与[待确认协议项](../protocol-issues.md)
- [中心穿越缺陷或回归台账](../testing/defect-log.md)
- [现有课程验收与限制](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)

## 可以直接引用的证据

| 主题 | 证据 |
| --- | --- |
| 中心跳动 | 高差 600 m、中心两侧各 1 m，旧 PPI 使用斜距与翻转的方位角，逻辑画面位置相差约 252 像素。水平投影将对应位移改为约 0.42 像素；俯仰 ±90° 可在圆心拾取，协议原始字段保持既有定义。 |
| 公开样本 | FHWA NGSIM US-101 视频转录，6,189 条有效记录、112 条轨迹、0 拒收，平均间隔 0.1 s。X/Y、速度的源单位分别为 ft、ft/s。 |
| 对比 | 提供真实车辆组和 20 目标固定种子模拟组的坐标、速度、采样间隔、路径统计及对照图。两个样本的来源、目标构成和采样周期不同。 |
| 算法 | 100 ms / 1.5 m 注噪下，位置 RMSE 2.105→1.465 m；500 ms / 0.5 m 下退化至 2.047 m，默认显示观测值。 |
| 自动化 | 基线 Windows 53 项 CTest 连续四轮通过；v1.1.0 注册 60 项，最终证据见后文。 |

- [NGSIM 官方来源、许可、原始字段及哈希](../../data/samples/ngsim/README.md)
- [Windows 中心穿越正上方截图](screenshots/center-crossing.png)
- [Windows 工作台 CSV 校验截图](screenshots/ngsim-validation.png)
- [Windows 工作台 NGSIM 回放截图](screenshots/ngsim-replay.png)
- [真实与模拟轨迹图](../algorithm/trajectory-v1.1/trajectories.png)
- [实测统计、完整算法表、参数和三档性能 CSV](../algorithm/trajectory-v1.1/README.md)
- [验收矩阵](../testing/traceability-matrix.md)

## 十分钟演示顺序

| 时间 | 操作 |
| --- | --- |
| 0–2 分钟 | 打开工作台、启动本机模拟，展示 PPI、航迹详情与量程。说明 iEye 协议保留范围。 |
| 2–4 分钟 | 切入历史页的中心穿越示例，校验载入，定位到 2、3、4 秒，查看圆心和原始斜距。 |
| 4–7 分钟 | 打开 NGSIM 样本，展示校验摘要，载入后播放、暂停、定位与倍速，然后在列表选择轨迹。 |
| 7–9 分钟 | 展示描述性对比图和两组滤波正反例，解释视频采样与公开数据局限。 |
| 9–10 分钟 | 展示三档性能、CTest 与平台安装包验证记录。 |

软件归档和现场操作以 [使用手册](../user-guide.md)为准。课程报告与答辩材料可从上述原始证据引用。

## 候选验收定位

- Windows 构建使用 MSVC 19.41.34123.0、Windows SDK 10.0.22621.0、Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2。
- 命令为 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild`。对应原生截图由同一构建目录的 `history_workspace_test.exe docs/deliverables/screenshots` 获取。
- CTest 与 A2 等原始日志可在开发工作树的 `build/week1-verification/runs/` 查阅，候选输出目录为 `build/clean-99af1699`。Linux/macOS 的安装与冒烟证据以本变更对应的 GitHub Actions 运行记录为准。
- Windows 候选连续四轮均为 60/60，A2 历史三份 CSV、10/50 Hz 本机回环和六档 PPI 图同时通过。对应日志为 `build/week1-verification/runs/20261213-162652-All-99af1699/`。首次候选回归发现映射测试只初始化了旧字段数，第二次发现离屏 FPS 的硬门槛受实机调度影响。两项已修正，原生帧率单独记录。
- Windows NSIS 1.1.0 候选包 SHA-256 为 `e10cfd9428e99cb05e5d10793b1eab8acb534b313db973d026f78f1726c468d8`。打包和冒烟命令分别见 `scripts/package_windows.ps1` 和 `scripts/verify_windows_install.ps1`。
