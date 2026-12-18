# UZH-FPV Leica 光学参考

Jeffrey Delmerico、Titus Cieslewski、Henri Rebecq、Matthias Faessler、Davide Scaramuzza，*Are We Ready for Autonomous Drone Racing? The UZH-FPV Drone Racing Dataset*，ICRA 2019。数据由苏黎世大学 Robotics and Perception Group 发布，原始样本与转换产物按 CC BY-NC-SA 3.0 分发。样本为室内正视第 3 段的 Leica MS60 原始日志，读取日期为 2026-12-14。[数据目录与许可](https://fpv.ifi.uzh.ch/datasets/) · [论文](https://rpg.ifi.uzh.ch/docs/ICRA19_Delmerico.pdf) · [官方原始 ZIP](https://rpg.ifi.uzh.ch/datasets/uzh-fpv-newer-versions/raw/indoor_forward_3.zip)

| 文件 | SHA-256 |
| --- | --- |
| `uzh-indoor-forward-3.zip` | `a180ad4f956132010df1c4c0ac049069904f7a86092664422943b9041ba07f21` |
| ZIP 内 `indoor_forward_3/leica.txt` | `e754a41ca0f89736d0e8c06bf9110c6360363f3293f8c1bb9b1677964051b5e3` |
| `uzh-leica-indoor-forward-3.csv` | `2659d5c7885fd99da91fc3e01fe115aa7849113035ae7d04313a81be21762e22` |

转换保留测量 X/Y/Z 米值。高度为原始局部 Z，按 X 右、Y 上绘制。航向是相邻位置位移相对于局部正 Y 顺时针的方向。速度为相邻观测的三维位移除以请求时间差。段首速度和航向留空。时间从首条有效请求起算，使用相对毫秒。实测相邻有效段内间隔中位数 50 ms。超过 500 ms 的缺口分段。原始 ZIP 保留全部记录。[发布者 Leica 读取格式](https://github.com/uzh-rpg/uzh_fpv_open/blob/master/python/uzh_fpv/leica.py)

```powershell
python scripts/convert_uzh_leica.py data/samples/uzh-fpv/uzh-indoor-forward-3.zip build/uzh-leica-replay
```

转换接受 1,545 条位置，保留 8 段，记录 117 条拒收的测量命令及 5 行非测量内容。换算后最大的逐点差分速度为 34.28 m/s，受不规则间隔和定位跳变影响。原始采集日志包含测量准备和结束时段，覆盖约 92.77 秒。按段隔点留出的 767 个参考位置，以相邻保留观测线性内插的 RMSE 为 0.1041 m。该误差度量仅针对 Leica 局部位置内插。工作台的估计轨迹另选显示，公开光学样本仅进入历史页。[逐条拒收及转换参数](conversion.json)
