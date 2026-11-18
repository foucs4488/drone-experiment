# AGENTS.md

开始任何工作前，必须阅读：
1. docs/source/software-engineering-course-spec.md
2. docs/source/ieye-radar-command-center-protocol-v1.00.07.md
3. docs/requirements/user-request.md
4. README.md
5. 当前成员 docs/roles/<A|B|C|D|E>.md
6. docs/data-dictionary.md、docs/protocol-issues.md、docs/development-workflow.md

原文提取缺失时停止相关实现并报告；本地存在 DOCX 时还要检查流程图/状态图。不得用README摘要代替原文。

硬约束：Qt界面、C++程序；Windows基线MSVC2022 x64、Qt6.12.0、C++17、CMake4.4.5、Ninja1.13.2；网络数据显式序列化，1字节对齐、小端序、发送前清零；协议冲突不得猜测；0x1006标注忽略；高级任务只针对仿真数据，不接真实武器或执行真实打击。

模块所有权：A环境和威胁评估；B协议/UDP/命令/根CMake/集成；C仿真/状态机/分组；D雷达显示/决策UI；E配置UI/测试质量/过程资料。未经负责人同意不改公共接口。

编码：C++17、RAII、固定宽度整数；UI不得阻塞网络；算法不依赖Qt Widgets/Socket；协议、仿真、坐标、状态、算法需测试；不提交build、IDE缓存、个人路径、Conda环境和二进制。

需求变更先登记Issue，说明来源/验收标准；模块负责人分析，B协调接口，E更新台账和测试。

Git：main稳定；develop集成由B维护；feature/fix短期分支；不直接推main/develop；PR写Issue、范围、接口影响、测试命令/结果；作者不自批；B集成，E检查证据。

Done定义：满足验收；PR审查；测试实际通过；文档/数据字典更新；无未说明协议假设；合并develop；E记录证据。
