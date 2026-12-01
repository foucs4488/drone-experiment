# 成员 A 开发环境自检

项目环境为 Windows x64、VS 2022 的 MSVC v143 x64 与 Windows SDK、C++17、Qt 6.12.0、CMake 和 CTest 4.4.5、Ninja 1.13.2。Conda 安装 Qt、CMake 和 Ninja。Visual Studio Installer 安装「使用 C++ 的桌面开发」、x64/x86 MSVC 组件和 Windows SDK。首次在 Conda PowerShell 按仓库的依赖清单创建 `drone-experiment`，已有环境可直接自检。[依赖清单](../../environment.yml)

从检出 A 功能分支的仓库根目录，在 Windows PowerShell 5.1 中运行。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module Env
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module Env -ShowWindow
```

第一条命令验证工具链并从 `tools/qt_env_check` 编译最小 Qt 程序。自检在 Windows 桌面会话显示一个短暂窗口，检查 Qt 运行时版本、x86_64 架构、Windows 平台插件和窗口可见状态，然后自动退出。第二条在冒烟检查后另外打开一个窗口，关闭窗口才结束。成功时打印 `PASS Env`，退出码为 `0`。脚本最后打印本次证据目录，包含 `summary.md`、`manifest.json`、编译及运行日志。[本机证据](../algorithm/evidence/2026-12-01/summary.md)

## 按失败阶段排查

| 现象 | 处理 |
|---|---|
| 普通 PowerShell 找不到 Conda | 在 Conda PowerShell 运行，或在自检命令末尾传入 `-CondaExe` 及本机 `Scripts/conda.exe` 的带引号路径。脚本也会检查已注册的项目环境。 |
| Conda 已找到，项目环境缺失或多份同名 | 缺失时按依赖清单创建。多份同名时先激活要验收的环境，再运行自检。 |
| 出现脚本执行策略错误 | 使用上面的进程级 `-ExecutionPolicy RemoteSigned`。若学校组策略仍阻止 Conda 激活，请保留错误日志并联系机器管理员。 |
| 普通 PowerShell 找不到 `cl.exe` | 自检通过 `vswhere` 查找包含 C++ 工具的 VS 2022，调用 `vcvars64.bat`。定位或初始化失败时，通过 Visual Studio Installer 核查 x64 工具和 Windows SDK。 |
| Qt package 或版本检查失败 | 检查 Conda 目标环境中的 `qt6-main`、`Qt6Config.cmake` 和 Qt DLL。CMake、CTest、Ninja 版本输出在对应的 `*-version.log` 中。 |
| 手动配置时 `-D` 参数拆开、环境路径无效 | PowerShell 中读取 `$env:CONDA_PREFIX`。含路径的 `"-DCMAKE_PREFIX_PATH:PATH=$env:CONDA_PREFIX/Library"` 应整体作为一个参数。CMD 的变量语法是 `%CONDA_PREFIX%`。 |
| Ninja 提示缺少 `build.ninja` | 先读 `*-configure.log` 中的第一处错误。配置成功后再构建。新验收自动分配独立目录，可保留旧 CMake 缓存供排查。 |
| CTest 返回 0 项 | 核对 CMake 源目录和构建目录。Qt 自检通过程序退出码检查。A2 独立入口必须启用 `BUILD_TESTING`，并先做 `ctest -N` 注册检查。 |
| 中文 MSVC 输出乱码或 Ninja 无法跟踪头文件 | 在同一控制台用相同的 UTF-8 代码页配置和构建。自检会在该进程恢复原代码页，原始构建日志按 UTF-8 保存。 |
| Qt 冒烟未看到可见窗口 | 使用有桌面的 Windows 会话，检查 `qt-check.log` 中的版本、平台插件和退出码。 |

## VS Code 源目录

CMake Tools 开发根工程时，建议在个人设置中使用 `"cmake.sourceDirectory": "${workspaceFolder}"`。指向 `tools/qt_env_check` 时，CMake Tools 只会配置 Qt 自检。命令行验收从脚本位置定位仓库，不读取 VS Code 设置。2026-12-01 现场核查，原工作区的配置已指向工作区根目录，根 CMake 无本地差异。

## 成员证据提交

每位成员在自己的机器运行 `-Module Env`，记录提交、版本、退出码和证据目录名。提交前检查 `manifest.json` 与 `qt-check.log` 的相关片段，分享时移除本机路径和其他个人信息。登记区分自动自检与人工验收，B 至 E 由各人提交实际记录。[五人登记表](member-verification.md)
