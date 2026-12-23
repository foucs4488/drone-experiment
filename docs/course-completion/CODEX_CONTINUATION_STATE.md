# 课程交付续接入口

此目录为保留现场的 verify/week1 工作树。开发分支位于 D:/drone-experiment/build/course-observation-v12。先切换到该工作树，再读取同名续接文件并核对 Git 状态。

```powershell
Set-Location 'D:/drone-experiment/build/course-observation-v12'
Get-Content -Raw -Encoding UTF8 -LiteralPath docs/course-completion/CODEX_CONTINUATION_STATE.md
git status --short --branch
git rev-parse HEAD
```

- 当前远端候选分支 codex/course-observation-v12 的 SHA 为 0937f7863d407cd5e696270812ea34c089545f0d。
- 被测候选应用代码 SHA 为 44bc621f87092d4d355a246e63b343738847bc68。main 保持 9ef88eb5b0c8f83620a9813f7930ebb8e1fdb4ac。
- 基线 63 项 CTest 四轮通过。候选 Windows、Linux、macOS 各 67/67。Linux 和 macOS 原生安装或挂载及冒烟通过。Windows 短时安装、回环、重启和卸载通过，120 秒验收仍为 PARTIAL。
- 原课程 C-05 至 C-07 为 PARTIAL。真实 CSV 可以替代历史页中的合成样本用于 PPI 和回放。高级观测评估仍读取合成场景。
- [草稿 PR #44](https://github.com/foucs4488/drone-experiment/pull/44) 尚未合入 main。未正式发布 v1.2.0。

Windows 补充诊断。应用自身日志显示，失败诊断中工作台曾收到本机 UDP 状态。长测缺失的证据是持续运行满时长及定时退出摘要，提前关闭的触发原因仍待确认。

最终候选复验。提交 0937f7863d407cd5e696270812ea34c089545f0d 的 Actions 49210059410 已通过。Linux 和 macOS 各完成全量 67 项测试及安装或挂载复验。最终候选包及日志下载至 build/course-observation-v12/build/pr44-final-artifacts，重新校验通过。

- Linux DEB SHA-256：870c2f6dcf45eeb8b6946493b5313451ff77fbc3ba1dc7bfd8f2292f02a756ce
- macOS DMG SHA-256：c5aae59187fabba384c158456e8a6a3735306b6f48c131090ebcbb8396d587bb
- Windows NSIS SHA-256：f9921121e4e5f2fe9d1a45986133c30a361c1a4beef861ed15b65919c0fd44dc

结束状态为候选草稿。进入开发工作树后，从 Windows 安装持续运行诊断继续。已经通过的基础回归、导入与 Linux/macOS 检查无需重复执行。
