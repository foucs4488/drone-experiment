# 第一周截图与验收证据归档

本目录中的 [ppi-layout-schematic.svg](ppi-layout-schematic.svg) 依据 D 的 PPI 固定课程样本演示绘制，明确不是实测截图。

真实截图由本地脚本生成。仓库目前不包含实际 PNG，避免使用不存在的图片链接或将示意图当作验收证据。

## 生成与归档

在已同步 develop 的 Windows PowerShell 执行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module D
```

脚本成功后终端显示 `Evidence:` 路径。打开该次运行的 `ppi` 子目录，核对真实六张 PNG（1/2/5/10/20/50 km）。手动操作界面可再加 `-ShowWindow`。选择 2–3 张代表性原图（建议 1、5、20 km）归档到 `docs/screenshots/week1/`，保留原始文件名，并补充来源运行目录、提交 SHA 和验收结果；只有文件实际存在后才将 README 链接替换为图片链接。不要提交整个 build 目录、个人路径日志或中间构建文件。

第一次记录的本机测试证据见 [集成周报](../weekly-reports/2026-11-24-integration-report.md)。
