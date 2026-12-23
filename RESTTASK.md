# 剩余工作（仅本地，2026-12-18）

开发工作树 D:/drone-experiment/build/final-course-completion。先检查远端 main、当前分支和两个工作树的状态。不要覆盖根目录遗留修改。功能入口 Ctrl+8，手册 docs/user-guide.md，手测表 docs/testing/manual-test-cases.md。

## 本轮现场

源码 bca36206154c46addba7c727a1f92eadf5077715，文档 c299cbf13405a6ace6cf0c7add57874aaf1dd107。远端 main 合并提交 f7415d23d7ce1b2e1bf46e8473627d2b119e6937 与 c299cbf 同树。#44、#45、#46 均已合并。集成 PR https://github.com/foucs4488/drone-experiment/pull/46，跨平台运行 https://github.com/foucs4488/drone-experiment/actions/runs/50318169553。Linux x64、macOS Apple Silicon 的 PR 安装作业均通过 77/77 及安装运行验证。合并后自动重跑 https://github.com/foucs4488/drone-experiment/actions/runs/50319568523 同样通过，Linux 与 macOS 各 77/77、安装运行及移除验证，状态帧跨度均为 3881 ms。Windows 当前增量构建 build/clean-8c379fbe，最终版本 CTest 四轮各 77/77，日志 build/final18.out 和 build/repeat18-2.out 至 build/repeat18-4.out。原生界面截图 build/native18。安装候选在 build/packages/plan18，实装记录在 verification-261cfe04/summary.txt。安装、连续收帧、重启和卸载均通过。SHA256SUMS.txt 与安装包同目录。

## 演示前

1. 请同学按手册从零操作，逐项记录实际结果和版本。重点覆盖双开、占用 42032、坏 CSV 拒绝、参数错误、满组、撤销和导出。用真实的英文与简体中文 Windows 各走一遍交互式安装，检查向导、架构错误、快捷方式和卸载。
2. 设计新的可视化桌面图标。保留现有资源直至确认设计。检查 16、32、48、256 像素、浅色深色桌面、任务栏、快捷方式和安装器。评估增加可选桌面快捷方式。当前没有新设计。
3. 联系课程教师确认 C-06 与 C-07 的抽象编组和本地确认是否满足课纲口径，记录反馈。协议 P-02、P-07 继续保留，0x1006 忽略。不得连接真实武器或生成交战控制。
4. 取授权脱敏样本核对字段、同一批号是否连续和毫秒时间基准。若异步采样导致每帧只有一个目标，先确定对齐窗口、过期和重号规则，再考虑增加有明确标识的时间窗模式。保留默认精确时刻。

## 后续工程和扩展实验

- 大表连续切帧、超密集同一帧、长文件名、跨屏 DPI、键盘可达性与低性能机器需独立基准。报告冷启动、输入延迟分位数、峰值内存和长测。检查滚动时横向列可见性、缩放和布局记忆。不可仅凭截图宣称达到 IDE 水平。
- 本地 COURSE_TASK_ACCEPTANCE_CHECKLIST.md 的扩展研究要求单独复核。新评分没有独立真值。先定义可验证的课堂任务与独立标注，再比较规则、WSM、TOPSIS、噪声、参数敏感性和消融。旧录像实验结果不能混用。按需要对同一快照比较贪心、K-Means、容量限制 K-Medoids 和轮转分组，记录指标、运行时间、原始数据与随机种子。
- Ctrl+8 目前是固定种子交叉场景及精确时刻浏览。可增加独立场景参数、播放暂停、组别过滤、批号复用警告和配置回读。现有 Ctrl+6／7 的播放和算法实验有不同用途。切源、换帧或重新评估前先导出，否则草案会清空。
- 正式发布前按项目流程跑干净构建、重复测试、安装及跨平台验证，整理真实组员和教师验收记录。合并 main 不等于正式发布。
