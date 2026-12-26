# 雷达监测工作台 1.3.0 复测指南

从[发布页](https://github.com/foucs4488/drone-experiment/releases/tag/v1.3.0)下载对应系统的安装包和 `OUC-Radar-Workbench-1.3.0-test-kit.zip`。登录有仓库权限的 GitHub 账号才能访问。无需安装开发环境即可用工作台做下面的测试。

## 首次安装

1. 对照同一发布页的 `SHA256SUMS.txt`。Windows 在下载目录用 `Get-FileHash .\OUC-Radar-Workbench-1.3.0-windows-x64-setup.exe -Algorithm SHA256`。macOS 用 `shasum -a 256`，Ubuntu 用 `sha256sum`，命令后附对应文件名。
2. 按[平台安装说明](../../../README.md#安装与首次运行)启动。Windows 安装包未签名，macOS 仅有临时签名且未公证。若设备要求受信任的签名，记录为受阻，遵守所在设备的安全策略。
3. 将测试包完整解压到可写目录。打开 `index.html` 可搜索和打印 43 项操作。测试数据在 `samples` 里，修改前先复制。公开样本的来源、使用条件和转换记录保留在对应子目录。
4. 回到工作台按 **F1**，确认版本号，输入测试编号。可以把帮助窗口放在旁边。完成一项后标记实际结果并写备注。点“保存进度”另存为自己的 `.radartest`。下次点“打开进度”恢复同版本的记录。导出空白记录始终得到全套未测试表。

![按编号打开测试手册并记录结果](manual.png)

## 按入口复测

| 要测什么 | 实际操作 | 判断依据 |
| --- | --- | --- |
| SIM-01、LIVE-01、NET-01 | Ctrl+2 选择交叉航线、8 个目标、种子 42。接收端就绪后启动本地仿真。Ctrl+1 选中目标，再切到 Ctrl+2 依次点待机、搜索 | [配置页](configuration.png)显示 PID 和执行结果。[实时页](live.png)中列表与图同步选中。[监控页](monitor.png)收帧随运行增加。ACK 0 只表示收到。截图采用独立端口和测试种子，实际端口、PID 和位置可不同 |
| FILE-01、FILE-02 | 按 Ctrl+Shift+P 搜“五列”，预览后确认替换。Ctrl+8 进入模拟决策，按默认参数评估并编组。下一帧再评估。另用制表符样例复测 | 第一帧 1001 为 27.50 分，1002 为 14.33 分。第二帧仅剩 1001，距离、速度、趋势三项分别是 19.68、8、21 分。两份文件的分数相同，指纹不同 |
| PLAN-02、07、08 | 检查并确认后导出 JSON。另选一帧，读回刚才的文件。先取消，再点“打开为草案” | 取消不改变当前帧。接受后回到原帧，重新确认后才能另存。换成另一种格式的数据再读回旧方案，程序应拒绝并保留当前内容 |
| FILE-03、04 | 打开样例副本，尝试把输出写回原件。再打开重复行样例。用外部编辑器删除副本的第 5 行，保存后重新校验 | 不能覆盖在用原件。重复记录定位到第 5 行，确认替换不可用。按 F8 查看问题，修正后可再次预览。只有确认替换才会清空旧方案 |
| HIS-03、04、HM-01 | Ctrl+5 打开 overhead-crossing.csv，校验后载入。拨到 3 秒，再按 4 至 5 秒过滤。分别导出坐标和统计，观察热力图 | 3 秒时轨迹经过中心。导出只含 4000 和 5000 毫秒，观测总数为 2。清空后旧图不能再导出 |
| UI-07、APP-01 | 保存测试进度，退出后重启。打开同一文件，检查备注和总计。最后再做卸载测试 | 用户记录与保存前一致，未执行的项仍为未测试。卸载后本版本安装文件与其创建的快捷方式消失 |

![五列样例的第二帧](example-second.png)

[重复行定位](rejected.png) · [方案读回确认](restore.png) · [内置方案](plan.png) · [完整用例和端口排查](../../testing/manual-test-cases.md) · [格式与单位](../../data/track-observation-csv.md)

**故障复现**　记下应用版本、系统、缩放比例、编号和从打开程序开始的步骤。按 Ctrl+J 查看运行日志。文件问题另附不含个人信息的最小样例、错误行和预览指纹。先用内置样例排除格式问题。未执行、受阻和实际失败请分开填写。

## 开发者复测

从仓库根目录按[构建说明](../../../README.md)准备 VS 2022、Windows SDK、Qt 6.12 和 Conda 环境。以下第一条脚本从新目录构建，完成四轮 CTest、10/50 Hz 回环、六个量程及用例编号核对。执行后检查控制台末尾的 Evidence 目录及其 summary.txt。执行失败时先保留日志。

```powershell
conda activate drone-experiment
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild
if ($LASTEXITCODE -ne 0) { throw 'Build or tests failed' }
$run = Get-ChildItem .\build\week1-verification\runs -Directory -Filter '*-All-*' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
$build = (Select-String -LiteralPath (Join-Path $run.FullName 'summary.txt') -Pattern '^Build: (.+)$').Matches[0].Groups[1].Value
.\scripts\verify_windows_workspace.ps1 -BuildDir $build
```

另用空闲的默认端口验证冲突处理和回收。先正常退出本机工作台和仿真端，避免占用 42031、42032。临时环境变量仅供本次测试。

```powershell
$prior = $env:RADAR_TEST_DEFAULT_PORTS
try {
    $env:RADAR_TEST_DEFAULT_PORTS = '1'
    ctest --test-dir $build -R '^workbench_lifecycle$' --repeat until-fail:3 --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Port test failed' }
} finally {
    $env:RADAR_TEST_DEFAULT_PORTS = $prior
}
```

**安装包复测**　用没有本产品安装记录和同名快捷方式的 Windows 测试账户。将下载的 EXE 放在当前目录，或使用[本地打包](../../../README.md#制作安装包)生成的路径。脚本在独立目录临时安装，检查开始菜单、版本和进程实际加载的运行库，记录两个程序的退出码、首末状态帧时间跨度和重启结果，最后卸载。任选桌面入口需要单独复测。

```powershell
$setup = '.\OUC-Radar-Workbench-1.3.0-windows-x64-setup.exe'
.\scripts\verify_windows_install.ps1 -Installer $setup -SoakSeconds 120
.\scripts\verify_windows_install.ps1 -Installer $setup -SoakSeconds 10 -DesktopShortcut
```

**测试包复现**　使用 Python 3.9 或以上版本，选择不存在同名 ZIP 的输出目录。脚本核对测试编号、链接和 ZIP 解压后的每个文件。

```powershell
python scripts/package_test_kit.py --output-dir build/test-kit
```

Linux 和 macOS 的构建、安装、启动与移除命令见[安装验证流程](../../../.github/workflows/installers.yml)。在 GitHub Actions 选择对应版本的提交，分别查看两个作业与 verification 文件。Windows 记录见[回归日志](../../testing/regression-log.md)。

这些步骤只验证本机教学模拟。协议未定项见[问题台账](../../protocol-issues.md)。自动化通过无法代替所有机器的实际操作、设备联调或教师对抽象编组的确认。
