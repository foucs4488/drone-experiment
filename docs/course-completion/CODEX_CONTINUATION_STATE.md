# 课程交付续接记录

更新于 2026-12-14。独立工作树为 `D:/drone-experiment/build/course-observation-v12`，分支 `codex/course-observation-v12`。进入工作树后先核对 `git status --short --branch`、`git rev-parse HEAD` 和 `git ls-remote origin refs/heads/main`。原根目录 `verify/week1` 的未提交文件和删除保留，备份入口见 [基线记录](2026-12-14-BASELINE.md)。

## 固定基线与已完成范围

- 远端基线 main 为 `9ef88eb5b0c8f83620a9813f7930ebb8e1fdb4ac`。PR #42 与 #43 已在该基线内，正式版本为 v1.1.0。原始课程 DOCX 和协议 DOCX 已查阅，协议三张嵌入图已检查。
- 基线 Windows 干净构建，四轮 CTest 各 63/63，10/50 Hz 本机 UDP 和 PPI 自检通过。
- `f58bd7a6f452874a49afff133af84494f607e7dd` 实现合成录像中断排序和独立真值评价。`1442b5f34011998ea0af03032cfe67910a2fbbb2` 实现受容量约束的复核分组及指标。
- 正式 Qt 新页实现评分和分组比较、回放、交互、后台计算与取消、实验导出。UZH-FPV 原始 ZIP、转换脚本、拒收报告和结果已留档。正式历史页真实载入 1,545 条、轨迹 8 段、页面拒收 0。转换层另外拒收 117 条源测量。Windows 全量 67/67，原生 Qt 回放和窗口图位于当前工作树 `build/native-final/`。

## 续接与门禁

1. 核对 `build/current-ctest.log`、`build/history-performance.csv`、`build/recording-before` 和 `build/recording-after`。比较同哈希输入的排名、分组与指标，保存实测证据和结果图。
2. Windows 使用 MSVC 2022 x64、Qt 6.12 和全新构建目录重新生成候选包，运行 `scripts/package_windows.ps1` 及 `scripts/verify_windows_install.ps1 -SoakSeconds 120`，核对安装、运行、重启、卸载及 SHA-256。
3. 通过候选 PR 发起 Ubuntu 24.04 x64 和 macOS Apple Silicon 原生工作流。核对两个平台的测试、安装冒烟、包与哈希，读取失败日志并保留状态。
4. 所有软件门禁通过后才可合并与正式发布。原课纲 C-05 至 C-07 包含威胁排序及打击能力。本轮范围为课堂合成观测与人工复核，原课纲条目状态为 PARTIAL。协议 P-01 至 P-14 等待外部确认。现场人员事项保持 MANUAL_PENDING。
