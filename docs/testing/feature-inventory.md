# 功能、代码与验证对照

手工用例见 [操作与验收记录](manual-test-cases.md)，历史独立模块的用例见 [测试计划](test-plan.md)。本表的自动测试列是可执行入口。[按版本复测](../final-delivery/v1.3/README.md)提供安装及运行方法，人工结果需要实际操作后填写。

| 编号 | 页面、入口和操作 | 代码与依赖 | 自动覆盖 / 边界 |
| --- | --- | --- | --- |
| APP-01 | 安装、快捷方式、启动、卸载、版本 | packaging/、安装验证脚本 | 按系统分别记录结果 |
| APP-02 | 二次启动、窗口激活、独立实例 | command_center/main.cpp、QLockFile、QLocalServer | workbench_lifecycle 检查激活回执 |
| APP-03 | Windows 文件版本、本地 MSVC 和 Qt 运行库、许可与隔离安装 | setup.nsi、command_center.rc、package_windows.ps1 | verify_windows_install.ps1 读取当前安装进程实际加载模块 |
| APP-04 | Windows 安装时可选桌面快捷方式、卸载检查 | setup.nsi | verify_windows_install.ps1 默认及 -DesktopShortcut，交互向导另测 |
| UI-01 | 活动栏、展开导航、Ctrl+1 至 Ctrl+8、工作区标签、Ctrl+P 搜索、离开时暂停离线回放 | workspace_page_controls.cpp、CommandCenterWindow | workspace、历史与复核页面测试 |
| UI-02 | 深色／浅色、状态栏、航迹检查器、字段详情、Ctrl+J 全局日志、分隔条 | ThemeManager、WorkspaceNavigationButton、CommandCenterWindow | workspace 查标题、导航、表格、日志对比度，并可保存截图 |
| UI-03 | F1 或顶栏帮助查看版本和快捷入口 | CommandCenterWindow、WorkspaceTools | workspace、workspace_tools |
| UI-04 | 三主题、原生标题栏、图标、前后切换与关闭标签、单击跳转 | ThemeManager、workspace_page_controls、build_workbench_icon.ps1 | workspace 验证三套调色板和图标，系统边框和快捷键手测 |
| UI-05 | Ctrl+P、Ctrl+Shift+P、Ctrl+O、本地单文件拖放与分流 | WorkspaceTools、workspace_page_controls | workspace_tools、workspace |
| UI-06 | 离线帮助搜索、保存和取消导出空白测试记录 | WorkspaceTools、Qt 资源、first-run.md、本表对应的操作手册 | workspace_tools 逐项检索、回读全部编号，verify_week1 校对两表 |
| UI-07 | 非模态帮助、逐项记录、保存和读回进度、异常拒绝和退出提醒 | GuideProgress、WorkspaceTools | guide_progress、workspace_tools |
| SIM-01 | 场景、数量、种子、时长、恢复默认、启动、停止 | SimulationPanel、RadarSimulator | workspace、workbench_lifecycle、scenario_unit |
| SIM-02 | 场景 CSV 导出、取消与行数上限 | history_simulation_export.cpp | history_csv、history_workspace |
| NET-01 | 待机、搜索、命令历史、端口、ACK、异常、超时重发 | ConfigPanel、RadarService、SimulationCommandResponder | local_system、config_command_integration、config_udp 系列；P-07 待确认 |
| NET-02 | 帧边界检查、重发序号、迟到 ACK 与带符号执行结果 | radar_protocol、CommandManager、RadarService | protocol_unit、network_integration、config_command_integration |
| LIVE-01 | 实时态势、滚轮量程、刻度、扫描线、点位、尾迹、列表、详情 | RadarView、TargetList、TargetDetail | local_system、ppi_geometry、ppi_projection、symbol_style、target_model |
| LIVE-02 | 实时顶栏、设置并启动仿真、状态超时、过期移除 | RadarDataAdapter、CommandCenterWindow | track_aging、local_system |
| LIVE-03 | 航迹复核、检测/外推、质量、连续丢失、帧龄、选中 | CommandCenterWindow::updateReview | workspace |
| LIVE-04 | 列表批号、类型筛选、数值排序、刷新选中保持 | TargetList | workspace、target_panel_sync |
| HIS-01 | 打开、NGSIM、UZH-FPV、中心穿越、模板、预览、时间、坐标、单位、映射、原点、来源 | HistoryPage、history_csv.cpp | history_csv、history_workspace、uzh_leica_conversion |
| HIS-02 | 校验、取消、报告、跳过坏行、载入 | HistoryPage、HistoryPlayback | history_workspace、history_benchmark 系列 |
| HIS-03 | 播放、暂停、倍速、时间轴、起止、ID、类别、估计航迹、详情与尾迹 | HistoryPlayback、trajectory_filter.cpp | history_replay、history_workspace |
| HIS-04 | 导出坐标和统计、导入设置、返回回放、清空 | HistoryPage、history_reporting.cpp | history_workspace，部分原生对话框待手测 |
| HIS-05 | 预览与校验核对文件内容、筛选为空时保护旧输出、完全清空 | HistoryPage、history_csv、history_reporting | history_workspace、history_csv、history_replay |
| HM-01 | 热力图、32/64/128 网格、整段/累计、回退、筛选、悬停、图例、PNG | HistoryHeatmapView、history_heatmap.cpp | history_heatmap、history_heatmap_ui |
| HM-02 | 空数据不保留热力图，PNG 样本数和格内峰值 | HistoryHeatmapView | history_heatmap_ui |
| REV-01 | 仿真复核、生成、步进、播放、暂停、筛选、容量和选组 | CourseReviewPage、simulation_review.cpp、review_grouping.cpp | course_review_workspace、course_review_grouping |
| REV-02 | 观测评估、场景、种子、数量、步进、播放、时间轴、执行、取消、方法、权重、容量、恢复、导出 | RecordingAssessmentPage、recording_risk.cpp、recording_groups.cpp | recording_assessment_workspace、course_recording_risk、course_recording_groups |
| CSV-01 | 航迹校验与决策、切源、时刻序号、批号筛选、排序、点选、字段详情 | ObservationPage、observation_dataset.cpp | observation_workspace、observation_benchmark 系列 |
| CSV-02 | 打开严格 CSV / TSV、模板、预览、进度、报告、取消／关闭、确认替换 | ObservationPage、CsvReader | observation_csv、observation_workspace |
| FILE-01 | 五列样例、模板、原件保护、导出回读 | SourceFile、HistoryPage、course_plan | history_csv、history_replay、history_workspace、observation_workspace、course_file_workflow |
| FILE-02 | CSV / TSV 严格校验、每帧目标数、SHA-256 与 JSON 追溯、历史列映射 | CsvReader、ObservationPage、course_plan、HistoryPage | observation_csv、history_csv、workspace_tools、course_file_workflow |
| FILE-03 | CSV 和 TSV 模板另存、跨页原件保护、五列模板极坐标映射 | OpenInputs、ObservationPage、SimulationPanel、HistoryPage | workspace_tools、history_workspace、history_csv |
| FILE-04 | 预览显示原始行号、F8 逐项定位、修复后重读 | CsvReader、ObservationPage、HistoryPage | observation_csv、history_csv、observation_workspace、history_workspace、workspace_tools |
| PLAN-01 | 模拟参数、评分、贡献、同分、容量、预留组 | course_plan、PlanPanel | course_plan、observation_workspace |
| PLAN-02 | 选中联动、移动、检查确认、撤销、操作记录、导出 | PlanPanel、ObservationPlot | observation_workspace，原生保存对话框手测 |
| PLAN-03 | 换源、换帧、拒绝、取消、失效和异步任务隔离 | ObservationPage | observation_workspace、observation_csv |
| PLAN-04 | 配置和取消生成场景，双源播放、暂停、单步、首帧 | ObservationPage、builtInDataset | observation_workspace、course_plan |
| PLAN-05 | 时序窗口、回归、单帧、分档、规则、加权及 TOPSIS 对照 | course_plan、PlanPanel | course_plan、course_comparison、observation_workspace |
| PLAN-06 | 组数、容量、空间权重、约束聚类、分组详情和重做 | course_groups、PlanPanel | course_plan、course_comparison、observation_workspace |
| PLAN-07 | JSON 方案预览、打开为草案、再确认、表格快捷撤销与重做 | PlanPanel、course_plan_io、WorkspaceTools | course_plan_restore、observation_workspace |
| PLAN-08 | 核对文件来源、参数、目标重算与容量，错误方案不覆盖 | course_plan_io、PlanPanel | course_plan_restore、observation_workspace |
| OPS-01 | 运行监控、端口、进程和 PID、帧率、状态、计数、日志、超时 | SimulationPanel、CommandCenterWindow | workspace、workbench_lifecycle，日志轮转待手测 |
