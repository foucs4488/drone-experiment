# 课程交付续接记录

## 2026-12-18 课程模拟

当前代码支持 Ctrl+8 的同源模拟决策流程，详见 [接口](../algorithm/integration-contract.md)、[测试](../testing/manual-test-cases.md) 与 [验收](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。下文为历史记录，远端状态以 Git 实查为准。

## 2026-12-16 集成候选

新工作树为 D:/drone-experiment/build/final-course-completion，分支 codex/final-course-completion。基于 PR #45 已合并的 main 提交 45777d5，将 PR #44 的四个提交纳入双亲提交 3f8a851。继续在新工作树验证，原候选和开发根目录作为历史现场保留。最新实测见 [候选软件验收](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。下方是 PR #44 当时的固定记录。

更新于 2026-12-14。独立工作树为 `D:/drone-experiment/build/course-observation-v12`，分支 `codex/course-observation-v12`。进入工作树后先核对 `git status --short --branch`、`git rev-parse HEAD` 和 `git ls-remote origin refs/heads/main`。原根目录 `verify/week1` 的未提交文件和删除保留，备份入口见 [基线记录](2026-12-14-BASELINE.md)。

候选功能已提交并推送，代码 SHA 为 `44bc621f87092d4d355a246e63b343738847bc68`。[草稿 PR #44](https://github.com/foucs4488/drone-experiment/pull/44) · [当前验收报告](2026-12-14-SOFTWARE_ACCEPTANCE.md)

## 固定基线与已完成范围

- 远端基线 main 为 `9ef88eb5b0c8f83620a9813f7930ebb8e1fdb4ac`。PR #42 与 #43 已在该基线内，正式版本为 v1.1.0。原始课程 DOCX 和协议 DOCX 已查阅，协议三张嵌入图已检查。
- 基线 Windows 干净构建，四轮 CTest 各 63/63，10/50 Hz 本机 UDP 和 PPI 自检通过。
- `f58bd7a6f452874a49afff133af84494f607e7dd` 实现合成录像中断排序和独立真值评价。`1442b5f34011998ea0af03032cfe67910a2fbbb2` 实现受容量约束的复核分组及指标。
- 正式 Qt 新页实现评分和分组比较、回放、交互、后台计算与取消、实验导出。UZH-FPV 原始 ZIP、转换脚本、拒收报告和结果已留档。正式历史页真实载入 1,545 条、轨迹 8 段、页面拒收 0。转换层另外拒收 117 条源测量。Windows 全量 67/67，原生 Qt 回放和窗口图位于当前工作树 `build/native-final/`。
- 原生 Linux 与 macOS 工作流各通过 67/67 CTest，已验证安装或挂载并实际运行。两个包均重新下载并校验 SHA-256。Windows 干净构建 67/67，同包完成短时安装、回环、重启和卸载。原始证据位于 `platform-2026-12-14/` 与本机 `build/windows-candidate-package/`。[候选 Actions](https://github.com/foucs4488/drone-experiment/actions/runs/49207664559)
- 真实 CSV 已能在历史页替代合成样本用于 PPI 和回放。高级观测评估仍限定为进程内合成输入。C-05 至 C-07 原课纲条目仍为 PARTIAL。

## 续接与门禁

1. 实验、排名和分组前后对照已核对并保存，复验命令和结果图见 [性能记录](../algorithm/evidence/2026-12-14/README.md)。
2. 第一项尚未通过的实测为 Windows 安装后 120 秒持续运行。两次可见长测没有工作台定时回环凭据。后台诊断记录工作台 6.83 秒提前退出，20 秒可见诊断在 4.77 秒退出，两次退出码均为 0。加强脚本判定后，同包 5 秒启动、回环、重启和卸载再次通过。需在独立 Windows 桌面会话核对工作台的关闭事件。复验命令如下。
3. 原课纲 C-05 至 C-07 保持 PARTIAL。协议 P-01 至 P-14 等待外部确认，现场人员事项保持 MANUAL_PENDING。PR #44 保持草稿，远端 main 仍为 `9ef88eb5b0c8f83620a9813f7930ebb8e1fdb4ac`，v1.2.0 正式发布门禁未通过。

```powershell
Set-Location 'D:/drone-experiment/build/course-observation-v12'
git status --short --branch
git rev-parse HEAD
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_windows_install.ps1 -Installer build/windows-candidate-package/OUC-Radar-Workbench-1.2.0-windows-x64-setup.exe -SoakSeconds 120
```
