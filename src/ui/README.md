# src/ui —— D 的显示模块

S1（数据适配层）与 S2（PPI 底图）的实现。**不修改 B 的 `src/protocol`、`src/network`、`tests`、根 `CMakeLists.txt`。**

## 文件职责

| 文件 | 作用 |
|---|---|
| `view_types.h` | 显示 DTO：`TrackItem` / `StatusItem`，字段与 B 的 `protocol::TrackData` / `StatusData` 一一对应，额外带 `receivedAtMs`（B 不提供时间戳，D 侧补） |
| `ppi_geometry.h` | 纯几何：极坐标 ↔ 屏幕、方位归一化、距离环步长。头文件实现，便于单测 |
| `radar_view.h/.cpp` | S2 PPI 底图：圆形边界、距离环、方位刻度、正北标识、量程切换、`mapToScreen` / `polarAt` |
| `radar_data_adapter.h/.cpp` | S1 适配层：把 B 的 `onTrack` / `onStatus` / `onError` 回调转成 Qt 信号，并在回调里打单调时间戳 |
| `demo/ppi_demo.cpp` | 底图自测程序（Mock 探针点，不依赖网络） |
| `../../tests/ui/ppi_geometry_test.cpp` | 几何单元测试（`ctest` 用例 `ppi_geometry`） |

## 独立构建与运行

```cmd
chcp 65001
cmake -S src/ui -B build/ui -G Ninja -DCMAKE_PREFIX_PATH="%CONDA_PREFIX%\Library"
cmake --build build/ui --parallel
ctest --test-dir build/ui --output-on-failure
build\ui\ppi_demo.exe
```

`ppi_demo` 启动后滚轮切换量程；控制台应打印 `MAPPING PASS`。

## 接入 B 的根工程

B 在根 `CMakeLists.txt` 里加一行即可（D 不自行修改根文件）：

```cmake
add_subdirectory(src/ui)
target_link_libraries(<command_center 目标> PRIVATE radar_ui radar_ui_adapter)
```

`radar_ui_adapter` 只在 `radar_network` 目标已存在时才生成（见 `CMakeLists.txt` 的 `if(TARGET radar_network)`）。

## Windows 构建环境注意（已实测）

- **vcvars 认不到非 C 盘的 Windows SDK**：若 Windows SDK 装在 `D:\Windows Kits\10`，`vcvars64.bat` 之后 `rc.exe`、`kernel32.lib` 都找不到（configure 报缺 `rc` 或 `LNK1104 kernel32.lib`）。需手工把 SDK 的 `Include\<ver>\{ucrt,um,shared,winrt,cppwinrt}`、`Lib\<ver>\{ucrt,um}\x64`、`bin\<ver>\x64` 补进 `INCLUDE` / `LIB` / `PATH`。
- **运行期缺 Qt DLL**：PATH 里要有 conda 环境的 `Library\bin`，否则 `ppi_demo.exe` 双击即退（也可用 `windeployqt` 拷 DLL）。
- 构建目录固定为 `build/ui`，已被 `.gitignore` 的 `/build/` 覆盖，不会进仓库。

## 接入方式（不改 B 的代码）

```cpp
radar::ui::RadarDataAdapter adapter;
adapter.attach(radarService);            // 覆盖 onTrack/onStatus/onError 三个回调
connect(&adapter, &radar::ui::RadarDataAdapter::trackArrived,
        this, &MyPanel::onTrackArrived); // 跨线程自动排队
```

约束：

- 回调在 `RadarService` 所属线程执行，槽函数只做 O(1) 入队 + `update()`
- 析构顺序：先 `adapter.detach()`，再销毁 `RadarService`
- `TrackItem` / `StatusItem` 已在适配层构造函数中注册元类型，可安全跨线程 emit

## 已知限制（对应契约 v1.1 §5.3）

- 无帧头：拿不到 `counter` / `sequence`，暂无法统计丢帧（G2）
- 无 `LinkInfo`：通信状态只能显示"最近一条错误文本"（G3）
- `receivedAtMs` 为适配层收到时刻，含排队延迟（G1）
- 目标符号层、列表/详情、状态条、决策视图（S3~S6）尚未实现
- 扫描线动画属 S3，本阶段无
