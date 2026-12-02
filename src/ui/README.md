# src/ui —— D 的显示模块

模块包含 S1.5 信号订阅和线程管理、S2 PPI 底图、S3 航迹符号以及 S4 列表、详情和双向选中。

## 文件职责

| 文件 | 作用 |
|---|---|
| `view_types.h` | 显示 DTO：`TrackItem` / `StatusItem`，字段对应 B 的 `TrackData` / `StatusData`；附加 `receivedAtMs`（B 的 `FrameMeta` 单调时钟，帧龄）、`receivedWallMs`（D 补的墙钟，界面显示）、`counter`/`sequence`（丢帧统计） |
| `ppi_geometry.h` | 纯几何：极坐标 ↔ 屏幕、方位归一化、距离环步长。头文件实现，便于单测 |
| `radar_data_adapter.h/.cpp` | S1.5 适配层：订阅 B 的 `trackReceived` / `statusReceived` / `errorOccurred` 信号，转成 D 的信号；`attach/detach` 幂等，绑定编号守卫过滤解绑前已排队的旧消息 |
| `radar_service_host.h/.cpp` | S1.5 线程管理：worker 线程内 `new` 服务，`start` 异步返回结果，`shutdown` 幂等非阻塞（stop → serviceStopped → quit → deleteLater），1 s 超时降级 |
| `symbol_style.h` | S3/S4 纯逻辑与视觉常量：类型→图标形状、尺寸→半径、配色、实心/空心判定、质量弧跨度与分档、丢失渐隐因子、尾迹缓冲、单调时钟、显示文本映射、命中拾取 |
| `radar_view.h/.cpp` | S2 PPI 底图 + S3 目标符号层 + S4 鼠标命中拾取：`setTracks` / `setSweepAzimuth` / `setSelectedTrack` / `trackClicked` 信号 |
| `target_list.h/.cpp` | S4 目标列表（批号/类型/距离/方位/速度/质量/状态）：单击 `targetSelected`、双击 `targetActivated` |
| `target_detail.h/.cpp` | S4 目标详情面板：选中目标 15 项字段（含帧龄、位置、质量/丢失） |
| `demo/ppi_demo.cpp` | 底图自测程序（Mock 探针点，不依赖网络） |
| `demo/symbol_demo.cpp` | S3 自测程序：6 类目标符号 + 尾迹 + 渐隐 + 选中 + 扫描线；`--render <png>` 出图，无参数进动画 |
| `demo/target_panel_demo.cpp` | S4 自测程序：雷达图 + 列表 + 详情三栏；`--render` 出图，`--check-sync` 走真实鼠标链路验证双向选中同步 |
| `../../tests/ui/ppi_geometry_test.cpp` | 几何单元测试（`ctest` 用例 `ppi_geometry`） |
| `../../tests/ui/adapter_signal_test.cpp` | T1/T2/T3 验收测试（`ctest` 用例 `ui_adapter_signals`） |
| `../../tests/ui/symbol_style_test.cpp` | S3 符号层纯逻辑单测（`ctest` 用例 `symbol_style`） |
| `../../tests/ui/target_model_test.cpp` | S4 文本映射/距离格式/命中拾取单测（`ctest` 用例 `target_model`） |

## 独立构建与运行

```cmd
chcp 65001
cmake -S src/ui -B build/ui -G Ninja -DCMAKE_PREFIX_PATH="%CONDA_PREFIX%\Library"
cmake --build build/ui --parallel
ctest --test-dir build/ui --output-on-failure
build\ui\ppi_demo.exe
build\ui\symbol_demo.exe --render symbol_s3.png
```

`ppi_demo` 启动后滚轮切换量程。`symbol_demo` 无参数进入扫描线动画窗口。
`radar_ui_adapter` 与 `ui_adapter_signals` 需要 B 的 `radar_network`，只在根工程构建时生成（独立构建自动跳过）。

## 接入 B 的根工程

B 在根 `CMakeLists.txt` 里加一行即可（D 不自行修改根文件；develop 已加）：

```cmake
add_subdirectory(src/ui)
target_link_libraries(<command_center 目标> PRIVATE radar_ui radar_ui_adapter)
```

## Windows 构建环境注意（已实测）

- **vcvars 认不到非 C 盘的 Windows SDK**：若 Windows SDK 装在 `D:\Windows Kits\10`，`vcvars64.bat` 之后 `rc.exe`、`kernel32.lib` 都找不到（configure 报缺 `rc` 或 `LNK1104 kernel32.lib`）。需手工把 SDK 的 `Include\<ver>\{ucrt,um,shared,winrt,cppwinrt}`、`Lib\<ver>\{ucrt,um}\x64`、`bin\<ver>\x64` 补进 `INCLUDE` / `LIB` / `PATH`。
- **运行期缺 Qt DLL**：PATH 里要有 conda 环境的 `Library\bin`，否则 exe 双击即退（也可用 `windeployqt` 拷 DLL）。
- 构建目录已被 `.gitignore` 的 `/build/` 覆盖，不会进仓库。

## 接入方式（B 的信号 → D 的信号）

```cpp
// 一、宿主：worker 线程 + 生命周期（GUI 线程调用）
radar::ui::RadarServiceHost host;
connect(&host, &RadarServiceHost::serviceReady, this, [&](RadarService *svc) {
    adapter.attach(svc);                       // 二、适配层订阅（幂等）
    connect(&adapter, &RadarDataAdapter::trackArrived,
            this, &MyPanel::onTrackArrived);   // 跨线程自动排队，S3~S5 直接用
});
host.start(local, 0, peer, port);              // 结果异步：serviceReady / serviceDown

// 三、关窗：等价于 closeEvent 里这两行，其余交给 host
adapter.detach();
host.shutdown();                               // 幂等、非阻塞、1 s 超时降级
```

约束：

- 槽内只做 O(1) 入队 + `update()`；渲染节流由 GUI 线程的 33 ms 定时器负责
- 适配层按连接句柄解绑，并用绑定编号过滤解绑前已排队的旧消息（契约 T2）
- `TrackItem.receivedAtMs` 是 B 的单调时钟，只能算帧龄；界面"最后更新时刻"用 `receivedWallMs`
- `serviceDown` 每个启停周期恰好发一次；重复 `shutdown()` 共用一次停止确认
- `serviceStopped` 在 worker 内触发退出，GUI 正常关窗使用异步 `shutdown()`。宿主析构时等待 worker 退出后再销毁线程对象。

### B–D 原生窗口联调

完成根工程构建后，在 Windows 桌面会话运行：

```powershell
& '<构建目录>\src\ui\adapter_signal_test.exe' --window -platform windows
```

T3 通过原生窗口关闭事件执行 20 轮，报告末帧到关窗的最长间隔和最慢停止耗时。T4 用本机 UDP 按 50 Hz 发送 3,000 帧，报告接收帧数、窗口绘制更新次数、最后绘制的帧计数和停止耗时。

## 已知限制

- 无 `LinkInfo`：通信状态先显示"是否在收数据 + 最近错误文本"，`linkChanged` 属第二批（G3）
- `counter` 范围与重置规则未确认：目前只传原值，丢帧率等规则定了再算
- 设备时间 `deviceTimestamp` 基准未确认：S4 详情显示原值并标注

## S3 视觉规范（第一版，待与 C/E 及验收要求对齐）

- 类型图标：未知△ / 旋翼● / 固定翼▷ / 直升机□ / 民航◇ / 车▭；三角与固定翼按航向旋转
- 尺寸（半径 px）：小 4.5 / 中 6 / 大 8 / 特大 10.5
- 实心 = 跟踪态检测点；搜索/检测点/外推点空心
- 配色按类型：未知琥珀 / 旋翼青 / 固定翼绿 / 直升机橙 / 民航蓝 / 车灰
- 质量弧：跨度 = quality × 3.6°；绿 >70 / 琥珀 40~70 / 红 <40
- 丢失渐隐：3 s 无更新开始渐隐，再 10 s 淡出完毕（13 s 后不再绘制；阈值待 C/D/E 确认）
- 尾迹：每目标最多 12 点、单点保留 3 s
- 选中：白色双圈 + 白色加粗批号（选中由 `setSelectedTrack` 驱动，S4 接鼠标拾取）

## S4 双向选中同步

- 地图左键点击：命中阈值 18 px 取最近目标 → 高亮 + 发 `trackClicked(id)`；圆内空白处发 `trackClicked(0)` 清除；圆外点击不改动选中
- 列表单击：`targetSelected(id)`；双击：`targetActivated(id)`（详情刷新）
- 接线示例见 `demo/target_panel_demo.cpp`：地图/列表任一来源选中后，同步到另外两处（地图高亮、列表行、详情面板）
- `target_panel_demo --check-sync`：模拟真实鼠标事件，验证 列表→地图/详情、地图→列表/详情、空白清除 三条链路
