# src/ui —— D 的显示模块

S1.5（信号订阅 + 线程管理）与 S2（PPI 底图）的实现。**不修改 B 的 `src/protocol`、`src/network`、`tests`、根 `CMakeLists.txt`。**

## 文件职责

| 文件 | 作用 |
|---|---|
| `view_types.h` | 显示 DTO：`TrackItem` / `StatusItem`，字段对应 B 的 `TrackData` / `StatusData`；附加 `receivedAtMs`（B 的 `FrameMeta` 单调时钟，帧龄）、`receivedWallMs`（D 补的墙钟，界面显示）、`counter`/`sequence`（丢帧统计） |
| `ppi_geometry.h` | 纯几何：极坐标 ↔ 屏幕、方位归一化、距离环步长。头文件实现，便于单测 |
| `radar_view.h/.cpp` | S2 PPI 底图：圆形边界、距离环、方位刻度、正北标识、量程切换、`mapToScreen` / `polarAt` |
| `radar_data_adapter.h/.cpp` | S1.5 适配层：订阅 B 的 `trackReceived` / `statusReceived` / `errorOccurred` 信号，转成 D 的信号；`attach/detach` 幂等，绑定编号守卫过滤解绑前已排队的旧消息 |
| `radar_service_host.h/.cpp` | S1.5 线程管理：worker 线程内 `new` 服务，`start` 异步返回结果，`shutdown` 幂等非阻塞（stop → serviceStopped → quit → deleteLater），1 s 超时降级 |
| `demo/ppi_demo.cpp` | 底图自测程序（Mock 探针点，不依赖网络） |
| `../../tests/ui/ppi_geometry_test.cpp` | 几何单元测试（`ctest` 用例 `ppi_geometry`） |
| `../../tests/ui/adapter_signal_test.cpp` | T1/T2/T3 验收测试（`ctest` 用例 `ui_adapter_signals`） |

## 独立构建与运行

```cmd
chcp 65001
cmake -S src/ui -B build/ui -G Ninja -DCMAKE_PREFIX_PATH="%CONDA_PREFIX%\Library"
cmake --build build/ui --parallel
ctest --test-dir build/ui --output-on-failure
build\ui\ppi_demo.exe
```

`ppi_demo` 启动后滚轮切换量程；控制台应打印 `MAPPING PASS`。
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
- 目标符号层、列表/详情、状态条、决策视图（S3~S6）尚未实现
- 扫描线动画属 S3，本阶段无
