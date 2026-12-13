# FHWA NGSIM US-101 样本

美国交通部联邦公路管理局（FHWA），**Next Generation Simulation (NGSIM) Vehicle Trajectories and Supporting Data**。发布者元数据将该数据集许可列为 [CC BY-SA 3.0 Unported](https://creativecommons.org/licenses/by-sa/3.0/)。此处按相同条款分发筛选后的原值。归属 FHWA，采集日期为 2005-06-15，访问日期为 2026-12-13（本机中国标准时间）。

- [官方数据目录](https://data.transportation.gov/Automobiles/Next-Generation-Simulation-NGSIM-Vehicle-Trajector/8ect-6jqj)
- [官方元数据及许可](https://data.transportation.gov/api/views/8ect-6jqj.json)
- [官方全量 CSV 出口](https://data.transportation.gov/api/v3/views/8ect-6jqj/export.csv?accessType=DOWNLOAD)
- [官方样本查询接口](https://data.transportation.gov/resource/8ect-6jqj.csv)

`us101.csv` 为 API 返回的原始 UTF-8 CSV 字节，保留列名、引号、数值和排序。SHA-256 为 `4d4182319990ee13f3c9ded6793abab8488d629db716fc7428c42870c3c1d8de`，456,227 字节，6,189 条记录。筛选 `location='us-101'`、UTC 14:50:15.000（含）至 14:50:21.000（不含），按时间、车辆、帧和 Socrata 行 ID 排序。

| 字段 | 含义与单位 |
| --- | --- |
| vehicle_id, frame_id | 路段内车辆编号和采样帧编号 |
| global_time | Unix 毫秒 |
| local_x, local_y | 路段横纵局部坐标，英尺；图上 X 向右、Y 向上，无地理真北语义 |
| v_vel, v_acc | 车辆速度 ft/s、加速度 ft/s² |
| v_class, location | 车辆类别代码和采集路段 |

本批次导入以路段和车辆编号分组，先按时间排序，同一组相邻记录相隔超过 1 秒时另起片段。不同文件数据集分别加载。软件以 0.3048 换算英尺和 ft/s，使用局部包围盒中心展示。加速度保留在样本中，可用于实验分层。轨迹由同步数字视频转录，名义采样 0.1 秒。短时间、单路段车辆样本仅用于离线回放、统计与受控噪声实验。

重取样本用 `python scripts/download_ngsim_sample.py OUTPUT.csv`。脚本默认校验已交付快照的条数和 SHA-256，验证后原子写入输出路径。
