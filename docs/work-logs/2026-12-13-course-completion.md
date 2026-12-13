# 2026-12-13 课程补齐实施记录

执行范围为项目负责人使用 Codex 维护的本轮软件改动。

- 保留原目录的删除与未跟踪文件，从远端 main 920d78c 创建独立工作树。基线的 60 项 CTest 连续四轮通过。
- 提交 fc0b8f1 将进程内合成 TargetTrack 接入数据质量核对、复核分组与 Qt 工作台，保留 A2、原有实时 UDP 和历史回放。
- 首次开发构建暴露新目标需要明确使用 UTF‑8 编译现有中文注释头。新增隔离用例在服务尚未就绪时发送一次 UDP，未通过。测试现在等待现有搜索服务就绪后再发送，保留接收及隔离断言。
- Windows 开发回归 protocol_unit、course_simulation_review、course_review_grouping、course_review_workspace 和 history_workspace 5/5。全量候选和安装平台记录见 [验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。
- 更新课程追踪、数据字典、算法接口并归档 2026-12-02 原报告。人工和权威确认项转入当前任务矩阵。

- 8530355 修复双 PPI 引起的测试控件选择歧义，原断言保留。固定候选 Windows 四轮 63/63、安装后闭环 123.60 秒、重启和卸载通过。Linux 和 macOS 各 63/63，真实包安装或挂载及冒烟通过。候选保持草案，C‑05 至 C‑07 余项记录在矩阵。
