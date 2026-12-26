# 总体架构 V0.1

## 1.3.0 文件与工作区

WorkspaceTools 把拖放、打开文件、命令查找与快捷键分派给已有页面。历史回放和模拟决策各自预览、校验和提交。解析时对原始字节计算指纹，历史页面校验时核对预览内容，严格输入经用户确认后整体替换 EvaluationDataset。课程方案回读使用当前数据重算并核对，成功后交给 PlanPanel 预览。

内置手册与测试用例作为 Qt 资源安装。GuideProgress 随非模态帮助窗口保留本次修改，通过 QSaveFile 写入进度。加载先验证整个候选集合，确认后替换。关闭帮助可以返回主窗口，关闭主窗口时检查未保存的进度。进度只记录人工判定，不修改观测和方案，也不向网络发送内容。

## 本机文件与进程边界

历史页与模拟页共用 OpenInputs 文件登记，按源路径和规范路径防止跨页导出覆盖当前输入表或读回方案。路径信息留在本机，不随结果导出。页面之间不传递观测或评分。历史坐标与统计在导出前捕获相同的 ID、类别和时间范围。写入使用 QSaveFile，提交前再检查取消。独立进程测试等待工作台输出带实际端口的 RECEIVER_READY，再检查该端口已独占，避免探测程序影响绑定。

## 本机实例和受管仿真

CommandCenter 先获取用户实例锁，接收已有实例激活请求，再异步绑定 UDP。仿真面板等待 RadarServiceHost 报告绑定成功。启动时通过 QProcess 获取 PID，核对仿真标准输出的两端端口，等待本地控制通道及首个有效状态帧后进入运行。启动与状态超时分别计时。关闭控制通道请求子进程正常退出，超时回收同一个 QProcess。RadarSimulator 无进一步子进程。

## 航迹校验数据流

用户 CSV 和固定种子生成的仿真通过 observation::Dataset 的相同记录与快照契约进入数据校验页。CsvReader 与历史导入共享字节解码和 CSV 行扫描。严格校验在后台处理列约束、值域、重复检查和稳定排序，只有确认才由 GUI 交换只读数据集指针。时间索引保存每帧记录范围，模型只呈现当前帧。PPI 独立投影，详情保留原值。现有实时数据、历史数据与合成录像观测评估各有独立数据流。

## 离线模拟决策

内置场景由 ScenarioConfig 和 TargetLifecycle 产生 TargetTrack。重建场景的后台任务通过取消标志控制，成功后才替换内置快照。CSV 预览不改变当前输入。500 ms 的播放定时器只前进帧索引，离开页面时暂停，计算始终用数据源原有的时间。course_plan.cpp 负责时序取样和评分，course_groups.cpp 在同一帧上分组，Qt 面板只管理显示和人工调整。比较程序将未来帧与评分输入物理分开。

ObservationPage 传递同一个只读 EvaluationDataset 和当前时刻序号。PlanPanel 用 QtConcurrent 执行评分编组与导出，工作线程只捕获数据、参数和取消标志。源切换清空两个表格的选择、方案和图形。两幅图共享投影坐标，分别维护高亮。QAbstractTableModel 按可见单元格读取评分。默认批号升序复用入库顺序。确认只改变本地状态。[评分、分组和交互契约](algorithm/integration-contract.md)

## 工作区布局

ThemeManager 统一维护石墨灰、浅色、深蓝。主题编号保存在 window/themeId，旧的 window/lightTheme 作为回退。Windows 原生窗口通过 DWM 请求同步边框和标题栏颜色，保留操作系统贴靠和调整大小行为。支持情况取决于系统。Qt 资源中的四旋翼和上下箭头、Windows 多尺寸图标均可通过 scripts/build_workbench_icon.ps1 复产。

左侧活动栏、顶部标签与快速跳转共用同一个页面栈。关闭标签只修改导航状态。连接日志使用单一只读文档，可从任何页面展开。当前页最小高度参与上下分隔条布局，切换主题时活动栏、表格、弹窗和绘图共用主题令牌。

根工程生成 `RadarSimulator` 和 `CommandCenter`。仿真进程使用 C 的运动模型、生命周期及状态机，经 B 的服务发送。指挥中心内有 D 的航迹显示和 E 的仿真配置，共享 B 的 worker 和 UDP 端口。配置与显示是否必须拆成独立 EXE 仍见 P-08。

```mermaid
flowchart LR
  C[场景和航迹生命周期] --> P[SimulationPublisher]
  P --> B[本机 UDP]
  B --> D[PPI、列表和详情]
  E[仿真配置] --> R[RadarCommandClient]
  R --> S[仿真状态机]
  S -->|ACK| R
  R -->|结果| E
```

发布链路复用 `TargetTrack` / `RadarStatus`、C08 适配、B 编解码和 D 信号。配置链路覆盖待机和搜索。A2 使用内置合成样本，可独立复现实验。

模块边界：B协议/网络；C仿真/状态机/分组；A威胁评估；D显示/决策界面；E配置UI/测试/项目资料。UI不解析原始字节；算法不依赖Qt Widgets/Socket；网络收发不阻塞UI；长算法不在UI线程同步执行。

实现范围与接口见 [接口审查](final-delivery/02-interface-review.md)。

## Windows 工作台

可执行入口使用 Qt 的原生主窗口。页面放在同一个工作区，由左侧导航切换。进程托管、场景首启和持久化由 `SimulationPanel` 与应用入口负责。航迹缓存依旧消费 `RadarDataAdapter`，质量复核和统计复用已解析字段。

由界面启动的子进程通过每次启动独有的本机控制管道绑定生命周期。关闭管道让子进程正常退出，1.5 秒后仍未退出才终止本次启动的进程。外部启动的仿真继续通过本机 UDP 接入。

## v1.1.0 数据流

```mermaid
flowchart LR
    UDP["UDP 仿真与实时输入"] --> Adapter["协议解码与实时适配"]
    Adapter --> PPI["实时水平 PPI / 原始详情"]
    CSV["本地 CSV / 内置公开样本"] --> Worker["后台预览、解析与字段校验"]
    Worker --> Normalize["单位换算与局部坐标"]
    Normalize --> Index["时间与轨迹索引"]
    Normalize --> Filter["逐轨迹 alpha-beta 估计"]
    Filter --> View["独立历史 PPI、列表、详情"]
    Index --> View
    Time["时间轴与回放时钟"] --> View
    Normalize --> Export["本地坐标/统计导出"]
    Index --> Heat["HistoryHeatmap · 时间区间与网格计数"]
    Filter --> Heat
    Time --> Heat
    Heat --> HeatView["历史热力图 / PNG"]
```

回放视图以源时间戳范围动态取帧，索引生成与 CSV 读取位于工作线程。UI 只消费已校验的快照，保存原始行关联。实时 PPI 与历史 PPI 各自维护数据和选择。A2 既有独立课程实验入口与根工程测试继续保留。

`HistoryHeatmap::reset` 绑定范围、格数、起点、ID 和类别。`advance` 接收按时间排序的记录、截止毫秒和可选估计索引，正向增计、回退扣减。数据集、筛选或坐标来源改变时重置。统计使用全部匹配记录，不受当前帧的可见轨迹上限影响。网格范围以当前数据集观测和估计的最大绝对水平坐标加 5% 边距确定，全零数据的半宽取 1 m。

历史 CSV 导入用零高度参考面计算 WGS84 水平位置，独立保留原高度。极坐标的四个正方向将理论为零的分量精确置零。分格前仅校正距整数边界不超过 `8 × double epsilon × side` 的浮点偏差。绘制与悬停共用按标题高度计算的绘图区，播放或回退时同步更新计数。

## 候选仿真复核数据流

CommandCenter → 独立场景与生命周期 → 合成 TargetTrack → 观测质量与复核分组 → 仿真复核 PPI、表格与详情。

场景采用 500 ms 虚拟步进，上限 32 条。分组读取暂停时的当前帧；换帧、换场景和修改容量使旧组失效。选择只改变本页高亮。网络 worker、历史解析 worker 与本页没有数据或命令连接。

## 合成观测评估数据流

观测评估页以已有课堂场景产生只读快照。QtConcurrent 工作任务计算虚构录像中断、独立可信度和容量分组。设置或时间变化时取消旧任务，完成信号交付同一批次的 PPI、排名、分组和实验记录。原始输入与算法输出写入不同 CSV，配置和哈希进入同次 JSON。公开 Leica 资料复用原历史页的预览、校验和回放链路。详见 [算法接口与数据流](algorithm/recording-assessment.md)。
