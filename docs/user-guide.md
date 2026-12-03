# 雷达配置程序使用说明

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
