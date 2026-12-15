# 雷达配置程序使用说明

## v1.1.0 数据导入和历史回放

1. 打开「历史数据」。点击「打开 CSV…」选择本地文件，也可使用「NGSIM 样本」或「中心穿越示例」。需要空白示例时点击「保存 CSV 模板」。
2. 检查前 20 条原始记录。选择时间格式、坐标类型和列映射。时间列支持 Unix 毫秒、Unix 整秒、含时区的 ISO 8601 或相对毫秒。每个有效记录需要一列时间、一列 ID、两列位置。
3. 本地 X/Y 选 m 或 ft。缺省原点是数据包围盒中心，也可输入原始单位的 `X,Y`。WGS84 地理坐标选经纬度列，原点格式为 `经度,纬度`，缺省采用最早有效点，转换到局部 ENU。极坐标选斜距及北向顺时针方位，距离选 m 或 ft。俯仰角缺失按 0° 处理并计数。高度、速度、航向与类别为可选列。NGSIM 使用 `global_time`、`vehicle_id`、`local_x`、`local_y`、`location` 和 `v_vel`，距离和速度为英尺及 ft/s。
4. 点击「校验全部记录」。错误摘要显示原始行号、重复、逆序、缺失字段、时间范围及轨迹数。若存在可跳过的坏记录，载入按钮给出跳过数量。文件级格式错误时重新修正文件后校验。文件上限 64 MiB、50 万记录、128 列、单字段 65,536 字符；空行不计记录，严重的 CSV 引号格式错误停止校验，行字段数不符纳入拒收报告。
5. 确认载入后拖动时间轴并使用播放、继续、暂停和四档倍速。可按完整轨迹 ID、已提供的类别代码和回放起止秒筛选，在列表或 PPI 点选轨迹，详情显示水平坐标、原始坐标、可用运动字段和源行号。尾迹使用当前所选轨迹历史点；超过 2 秒无观测的点退出当前帧。单时刻数据可直接检查。极密的当前帧标出截断，可用完整 ID 查询。
6. 可切换「显示估计轨迹」，空心点表示估计。「导出坐标 CSV」输出投影后的米制观测值，「导出轨迹统计」作用于当前 ID、类别和时间区间筛选，默认统计全部轨迹。导出的文本前缀保护表格公式，带公式前缀的文本 ID 重新导入时会包含该保护字符。导出为本地文件。
7. 切回导入设置暂停当前回放，替换数据集时重建列表、尾迹和选择，或点击「清空数据集」。实时和离线页使用独立数据和绘图缓存。

实时 PPI 以水平距离显示距离环，详情仍显示斜距与俯仰角。离线中心穿越示例可在 3 秒定位到正上方，2 秒和 4 秒的位置分处圆心两侧约 1 米处。样本来自 [FHWA](../data/samples/ngsim/README.md)，由视频转录，图上的局部 X/Y 使用路段方向。

## 轨迹热力图

1. 在「历史数据」打开自己的 CSV 或「NGSIM 样本」，点击「校验全部记录」，确认后载入有效记录。在回放页勾选「轨迹热力图」，取消勾选可回到原来的 PPI。
2. 「整个区间」汇总起止秒之间的记录。「累计到当前」只统计起始秒至当前播放位置的记录，回拖时间轴会移除之后的点。两种模式均包含起止时刻。右侧列表始终显示当前帧。
3. 可用完整轨迹 ID、类别和区间筛选。默认使用原始观测，勾选「显示估计轨迹」后改用估计坐标。32 × 32 适合稀疏样本，64 × 64 为默认，128 × 128 可查看更细分布。网格边长以米显示。
4. 悬停可查看格内点数及中心坐标。空格透明，颜色从蓝到红按当前非空格的 1 点至峰值对数映射。峰值为 1 时统一蓝色。每条有效记录只计一次，不对采样间隔做补偿。采样频率会影响结果，跨图比较时请同时核对格长、时间区间和图例。
5. 点击「导出 PNG」会暂停回放，保存当前图、时间范围和图例。省略扩展名时自动补上 `.png`，其他格式会提示重新选择。无匹配点时无法导出。更换或清空数据集会退出热力图模式。

## 1. 当前范围

当前配置程序只开放 `0x1003` 待机命令，提供两种运行方式：

- Mock 模式：显示“模拟模式：未连接真实通信服务”，不发送网络数据。
- 本机 UDP 仿真：显示“本机 UDP 仿真”，通过 B 的 `RadarCommandClient` 与 `radar_config_fixture` 交换真实 UDP 报文。

两种模式都只使用本机回环，不连接真实雷达。

## 2. 构建与启动

在安装了 Visual Studio 2022 x64、Windows SDK 和 `drone-experiment` Conda 环境的开发者 PowerShell 中，从仓库根目录执行：

```powershell
cmake -S apps/command_center/config -B build/config -G Ninja `
  -DCMAKE_CXX_COMPILER=cl `
  -DCMAKE_PREFIX_PATH="E:/APP/miniconda3/envs/drone-experiment/Library" `
  -DBUILD_TESTING=ON
cmake --build build/config --parallel
.\build\config\radar_config_demo.exe
```

本机 UDP 模式需要从根工程构建：

```powershell
cmake -S . -B build/e02 -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_CXX_COMPILER=cl `
  -DCMAKE_PREFIX_PATH="E:/APP/miniconda3/envs/drone-experiment/Library" `
  -DBUILD_TESTING=ON
cmake --build build/e02 --parallel
ctest --test-dir build/e02 --output-on-failure
```

运行前先启动测试端：

```powershell
.\build\e02\radar_config_fixture.exe --port 42031 --scenario ack0-success
```

再启动配置程序：

```powershell
.\build\e02\apps\command_center\config\radar_config_udp_demo.exe `
  --port 42031 --local-port 42032
```

`--port` 是仿真端端口，`--local-port` 是配置端本地 UDP 端口。

演示时建议使用固定端口 `42031` 和 `42032`，启动前确认端口空闲。若省略
`--local-port` 或设置为 `0`，系统会动态分配端口，程序启动后打印：

```text
LOCAL_PORT <实际端口> PEER_PORT <仿真端端口>
```

固定端口方案先启动仿真端，再启动配置端；动态端口方案先启动配置端，
再把打印出的 `LOCAL_PORT` 配置给 C 的仿真端。

自动测试：

```powershell
$env:QT_QPA_PLATFORM = "offscreen"
ctest --test-dir build/config --output-on-failure
```

## 3. 模拟场景

窗口顶部可以选择以下模拟结果，然后点击“待机”：

| 场景 | 模拟行为 | 最终显示 |
|---|---|---|
| ACK 0 → 成功 | 先返回 ACK 0，再返回 ACK 1 | 执行成功 |
| 执行失败 | 返回 ACK -1 | 执行失败 |
| 仅返回 ACK 0 | 返回 ACK 0，等待最终结果后超时 | 已收到，执行结果未确认 |
| 无应答 | 不返回任何 ACK | 未收到雷达应答 |
| 传输错误 | 模拟 UDP 发送失败 | 发送错误 |
| 首次重发成功 | 首发无应答，第一次重发收到 ACK 1 | 执行成功，重发次数 1 |

Mock 模式的重发次数是固定模拟值；本机 UDP 模式使用 B 的真实发送、ACK 关联和重发逻辑。

### 3.1 连接 C 的本机仿真雷达

C 提供的 `simulation_radar_fixture` 可以和配置窗口分别启动：

```powershell
# 终端一：C 仿真端
.\build\e02\src\services\simulation_radar_fixture.exe `
  --port 16280 --ack-mode zero-then-success --ack-delay-ms 300

# 终端二：E 配置端
.\build\e02\apps\command_center\config\radar_config_udp_demo.exe `
  --port 16280 --local-port 16281 --verify-ports
```

预期配置端输出：

```text
LOCAL_PORT 16281 PEER_PORT 16280
```

仿真端支持的 `--ack-mode` 包括：

- `success`
- `zero-only`
- `zero-then-success`
- `zero-then-failure`
- `no-ack`
- `retry-success`

`--initial-state` 可用于验证 `standby`、`search`、`tracking` 和 `initializing` 状态。演示时使用 `--ack-delay-ms 300`，便于观察 ACK 0 到最终结果的过渡。

## 4. 状态含义

| 状态 | 含义 |
|---|---|
| 发送中 | 请求已提交，等待雷达应答 |
| 雷达已收到 | 收到 ACK 0，只表示雷达收到，不代表执行成功 |
| 执行成功 | 收到 ACK 1 |
| 执行失败 | 收到 ACK -1 |
| 已收到，执行结果未确认 | 收到 ACK 0，但最终结果等待超时 |
| 未收到雷达应答 | 首发及重发后均没有收到 ACK |
| 发送错误 | 本地发送或队列出错 |
| 等待上一条命令完成 | 同一时间只允许一个在途命令 |
| 本地等待已取消 | 配置界面解绑或服务停止 |

ACK 0 不能显示为“执行成功”。界面按钮在某条命令进入终态前保持禁用。

## 5. 操作历史

每次命令追加一行历史，包含：

- 提交时间；
- 命令名称；
- requestId；
- 当前或最终状态；
- ACK 值；
- 重发次数；
- 错误或结果说明。

历史仅保存在当前进程内，关闭程序后清空。

## 6. 当前禁用的功能

以下按钮保留展示，但不能发送：

- 搜索；
- 跟踪或取消跟踪；
- 展开或撤收；
- 雷达位置配置；
- IP 配置；
- 频点配置；
- 杂波抑制和误差补偿。

这些功能等待协议确认和后续 API 接入后逐步开放。禁止通过手工构造报文绕过界面禁用。

## 7. 常见问题

### 点击待机后一直显示发送中

检查所选模拟场景。无应答和仅 ACK 0 场景会等待模拟时间结束；如果程序异常退出，应查看 CTest 和构建日志。

### 关闭窗口后仍显示 busy

正常情况下，`ConfigPanel` 析构会解除控制器绑定，在途请求进入 `Cancelled`。若仍 busy，应运行：

```powershell
ctest --test-dir build/config -R config_controller --output-on-failure
```

### 看到 ACK 0 但不知道是否成功

ACK 0 只代表雷达收到命令。只有 ACK 1 才显示执行成功；ACK 0 后没有最终结果时显示“执行结果未确认”。

## 8. 当前限制

- 没有连接真实雷达或正式网络设备。
- 尚未与 C 的完整雷达仿真程序进行系统联调。
- 搜索、跟踪、位置、IP 等配置仍按协议阻塞处理。

## 候选仿真复核

1. 进入「仿真复核」，选场景、种子和目标数后点「初始化场景」。
2. 用「下一帧」或「播放」查看合成观测。左侧 PPI 与右侧观测表、详情的批号选择同步。表中可按外推、检测、排除或有复核项过滤。
3. 在「复核分组」选虚拟组数及每组上限，再点「生成复核分组」。超出容量时调整配置。点击组行会在本页 PPI 加同色虚线圈。
4. 每个新场景、新帧和分组配置变化会使上一次结果失效。保留一帧核对时，可先暂停。
