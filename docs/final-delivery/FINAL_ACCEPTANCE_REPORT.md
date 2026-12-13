# v1.2.0 候选软件验收

[2026-12-02 原始历史报告](2026-12-02-FINAL_ACCEPTANCE_REPORT.md) · [逐项课程矩阵](../course-completion/task-coverage-matrix.md) · [人工待办](../course-completion/manual-checklist.md)

## 基线

本次以远端 main `920d78ca8a07a391b94286b597359bd0583177b0` 开工。原目录的本地删除、替换文件、任务说明和图片保留，开发进入独立工作树 `build/course-v12` 与短期分支 `codex/course-completion-v1.2.0`。本地原始 DOCX 未在仓库检索中发现，嵌入图示未核验。

Windows x64 使用 MSVC 19.41.34123.0、Windows SDK 10.0.22621.0、Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2。原有 60 项 CTest 连续四轮通过，历史 A2 三份产物匹配、10/50 Hz 回环及六档 PPI 原生检查通过。

- 命令为 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild`。
- 本机基线原始目录为 `build/week1-verification/runs/20261213-202923-All-174827ec/`。

## 候选实现

- 进程内场景直接向新的观测质量复核传入 `TargetTrack`，加上确定性核对规则和容量受限的复核分组。正式 Qt 页具备场景、播放、筛选、解释、组配置、选择与错误反馈。
- 保留协议核心与 v1.1.0 功能，包括本机 UDP 链路、PPI、稀疏与大文件历史回放。协议审查扩展关键固定测试向量。
- C‑05 至 C‑07 以 PARTIAL 记录。本次增量处理仿真观测质量，A2 历史离线实验独立复现。正式 v1.2.0 发布门禁保持阻塞。

## 执行说明

现有协议问题继续按 P‑01 至 P‑14 追踪。真实设备、教师协议判断和课程现场记录有各自的证据要求。候选构建与安装结果以本报告后续实测记录以及证据包为准。
