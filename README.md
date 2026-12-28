# 维序 MaintFlow · 设备运维协同客户端

维序是面向车间值班、维修和复核人员的 **Qt 5 桌面客户端**。一张故障工单串起从报障到复核的完整过程。交班时，值班员可把所有未结工单汇总为交接清单。故障关闭后，系统将根因、处理方案和验证结果归档为 Markdown 案例，方便下次按设备编号或故障码查找。

**技术栈**　C++17 · Qt 5.15 · Qt Widgets · Qt Concurrent · Qt WebSockets · Automerge · MySQL 8.4 · CMake

[快速开始](#快速开始) · [工单操作示例](docs/OPERATIONS.md) · [构建客户端](#构建客户端) · [数据与文件位置](#数据与文件位置) · [数据库部署](docs/MYSQL.md) · [架构说明](docs/ARCHITECTURE.md) · [优化记录](MaintFlow性能优化过程.md)

## 从报障到案例复用

以 3 号空压机停机为例，以下设备编号和故障码仅作演示。现场人员手动登记故障，客户端不直接采集设备信号。

| 岗位 | 在客户端完成的操作 | 工单变化 |
| --- | --- | --- |
| 值班员 | 登记设备 `AC-03`、故障码 `E104` 和现场现象，选择“停机”优先级 | 新建 → 待接单 |
| 维修员 | 在“停机未结”中接单，追加排查记录，填写根因和处理方案 | 待接单 → 处理中 → 待复核 |
| 复核人 | 资料不足时填写退回原因，维修员补充后再次提交 | 待复核 → 处理中 → 待复核 |
| 复核人 | 填写验证结果并关闭工单，系统自动生成维修案例 | 待复核 → 已关闭 |
| 下一班组 | 在知识库检索 `E104`，或从已关闭工单选择“参考此单报障” | 原单保留，需要时新建关联工单 |

接单人负责提交复核，另一账号负责退回或关闭。每轮处理方案和退回原因都保存在工单时间轴中。交接清单包含**全部未关闭工单**，不受当前列表筛选影响，保存后保留交班时的内容。

## 快速开始

### 当前演示环境

> 从 MyBase 升级时，先按[构建客户端](#构建客户端)重新配置 CMake 并构建 `MaintFlow`。旧的 `MyBase.exe` 仍是原版本。保留项目目录、`.local` 和原有服务、数据源及账号名称即可沿用已有配置，无需迁移数据库。

以下步骤适用于已经安装 `MyBaseMySQL84` 服务、配置 `MyBaseTeam` 数据源并保留 `.local` 目录的 Windows 电脑。**已有演示库无需再次运行建表脚本。** 如果只有源码，请转到[首次部署](#首次部署)。

1. 在项目根目录打开 PowerShell，确认服务状态为 `Running`，再启动已构建的客户端。

   ```powershell
   Get-Service -Name MyBaseMySQL84
   .\out\build\release\MaintFlow.exe
   ```

2. 登录窗口中的工作区应为 `MyBaseTeam`。如需调整，展开“连接设置”，选择 **MySQL Unicode 数据源（QODBC）**，填写数据源名称 `MyBaseTeam`。
3. 使用创建演示账号的 Windows 用户打开 `.local\TeamDemo\MaintFlow-Login.cmd`。按下表选择账号，在登录窗口填写账号并粘贴密码，随后清空剪贴板。

   | 按键 | 演示岗位 | 登录账号 |
   | --- | --- | --- |
   | `1` | 值班员 | `mybase_duty` |
   | `2` | 维修员 | `mybase_tech` |
   | `3` | 复核员 | `mybase_review` |

4. 登录后默认进入运维工作台。如果上次会话有笔记或草稿需要恢复，客户端会优先打开知识库。空工作区可按 `Ctrl+Shift+N` 登记第一张工单。

演示服务仅监听 `127.0.0.1:3306`，其他电脑无法直接接入。项目包含演示库和加密凭据，移动或分发前请先查看[数据与文件位置](#数据与文件位置)。

### 首次部署

1. 按[构建客户端](#构建客户端)准备 Qt 5 桌面程序，或使用已经部署完整运行库的程序包。
2. 团队已有工作区时，向管理员获取连接信息和独立账号。新建工作区时，由管理员按 [MySQL 部署说明](docs/MYSQL.md) 在新空库中执行[初始化脚本](deploy/mysql/schema.sql)，配置 TLS、证书验证和账号权限。
3. 各工作站使用同一团队库。选择 `QODBC` 时填写预先配置的 Unicode 数据源名称，选择 `QMYSQL` 时填写服务器、端口和数据库名。客户端记住连接参数与账号，不保存登录密码。

工单、处理记录、笔记、标签、模板、修订和书签由 MySQL 团队库共享。仅处理工单时无需启动协作服务。多人同时编辑一篇普通笔记时，另行配置[实时协作服务](#实时协作服务)。

## 工作台与快捷键

| 快捷键 | 操作 |
| --- | --- |
| `Ctrl+0` | 打开值班概览，查看待接单、处理中、待复核、停机未结和我在处理的工单 |
| `Ctrl+1` | 打开故障工单，按状态、优先级、设备编号或关键词筛选 |
| `Ctrl+Shift+N` | 登记故障 |
| `Ctrl+2` | 进入知识库，继续编辑已打开的文档 |
| `Ctrl+K` | 聚焦知识库搜索，查找案例和交接清单 |
| `Ctrl+C` | 在工单列表中复制工单号，在处理时间轴中复制选中记录 |
| `F5` | 刷新当前工作区，保留正在编辑的笔记正文 |

概览展示近七天的报障和结单趋势、优先处理事项及最近 6 条班组动态。点击指标可筛选队列，点击动态可跨页定位工单。运维页默认每 15 秒轮询更新，切换到知识库、最小化窗口、打开模态表单或等待查询期间会暂停自动刷新。可在导航栏关闭自动刷新。

## 客户端实现

| 场景 | 实现方式 |
| --- | --- |
| [值班概览](src/ui/widgets/workoverview.cpp) | 使用 Qt Widgets 组织工作区，QPainter 绘制七日报障与结单趋势，悬停可查看每日数量 |
| [工单列表](src/ui/models/workorderlistmodel.cpp) | 使用 QAbstractListModel 和 QStyledItemDelegate 每页展示最多 50 条摘要，按工单 ID 增量更新行，保留选中项与滚动位置 |
| [异步刷新](src/ui/controllers/workdeskcontroller.cpp) | QtConcurrent 和 QFutureWatcher 调度概览、列表及详情读取。关键词输入防抖 220 毫秒，同时只执行一个任务，繁忙时仅保留最新待处理请求 |
| [工单详情](src/ui/widgets/workorderdetails.cpp) | 处理时间轴突出退回记录。详情与列表版本不一致时[重新读取队列](src/ui/widgets/workorderboard.cpp)，提交时校验版本，防止并发覆盖 |
| [案例检索](src/infra/repositories/mysqlsearchrepository.cpp) | 结合 MySQL 中文全文索引、原词核对和多标签筛选。单字等无法可靠分词的查询可回退到字面匹配 |
| [编辑与恢复](src/ui/widgets/noteeditor.cpp) | 支持 Markdown 多标签编辑、分屏预览、文档大纲、修订对比与书签。输入停顿 700 毫秒后自动保存，切换标签和退出时补写待保存内容 |
| [文档协作](src/collaboration/collaboration_client.cpp) | Qt WebSockets 传输变更，Automerge 合并并发编辑。支持远程选区、离线消息重传、服务端确认和房间快照 |

知识库还支持巡检与保养模板、笔记加密、Markdown／HTML／PDF 导出和可选的 AI 写作。详见[桌面端功能说明](docs/LOCAL_FEATURES.md)。

## 架构

源码按职责分层，编译为 9 个静态库。

| 静态库 | 职责 |
| --- | --- |
| `MaintFlowCore` | 领域实体、仓储接口（`IWorkDeskReader`、`I*Repository`）、`AppSettings` |
| `MaintFlowMarkdown` | Markdown 解析、语法高亮、HTML 渲染 |
| `MaintFlowSecurity` | AES 加密、口令 KDF、凭据库（Vault/DPAPI）、草稿保护 |
| `MaintFlowInfra` | `DatabaseManager`、MySQL 连接与工作区校验、工单和知识库的仓储实现 |
| `MaintFlowServices` | 工单流转、案例归档、交接班、知识库、自动保存和会话恢复 |
| `MaintFlowAi` | OpenAI 兼容 AI 写作服务 |
| `MaintFlowCollaboration` | Automerge 共享文档与协同客户端（桌面端与服务端共用） |
| `MaintFlowApp` | `ApplicationContext` 负责依赖装配与初始化时序 |
| `MaintFlowUI` | 主窗口、运维工作台、知识库视图、交互控制器、列表模型和自绘委托 |

主程序依赖 `MaintFlowUI` 和 `MaintFlowApp`。业务层通过仓储接口读写数据，`ApplicationContext` 负责注入 `MaintFlowInfra` 的实现。

工作台的[后台读取实现](src/infra/repositories/mysqlworkdeskreader.cpp)在工作线程创建独立的数据库连接，在同一个只读事务中读取当前页面所需数据。工单写入经过 [WorkOrderService](src/services/workorderservice.cpp) 校验，复核关闭时将工单状态、处理记录和维修案例放在同一事务中提交。详见[架构说明](docs/ARCHITECTURE.md)。

## 构建客户端

### 环境要求

- Windows 10/11 x64。
- CMake 3.25 或更新版本，以及 Ninja。
- Visual Studio 2022 或更新版本的 C++ x64 工具链和 Windows SDK。
- Qt 5.15（示例使用 5.15.19），包含 Core、Sql、Concurrent、Gui、Widgets、WebEngineWidgets、PrintSupport、Network、WebSockets、Qml、Quick、QuickWidgets、QuickControls2、Svg。启用测试时还需要 Qt Test。
- 桌面端需要匹配 Qt 版本和程序位数的 `QMYSQL` 插件及其客户端库，或 `QODBC` 插件和 MySQL Unicode ODBC 数据源。独立协作服务需要 `QSQLITE` 插件。
- Git、Rustup 和 Cargo。Automerge C 依赖通过 CMake FetchContent 固定提交下载，首次配置需要网络。

Automerge 依赖内的 `rust-toolchain.toml` 固定 Rust 1.90，Debug 构建使用该工具链。Release 构建使用 nightly 和 `rust-src` 执行 `-Z build-std`。请同时安装两者。

```powershell
rustup toolchain install 1.90-x86_64-pc-windows-msvc
rustup toolchain install nightly-x86_64-pc-windows-msvc --component rust-src
```

### Release 构建与启动

在已加载 Visual Studio x64 C++ 工具链的 PowerShell 中进入项目根目录。把 `$qtRoot` 改为实际 Qt 5.15 MSVC 套件目录。以下设置只影响当前 PowerShell 会话。

```powershell
$qtRoot = "D:\qt_2\5.15.19\msvc2022_64"
$env:Path = "$qtRoot\bin;$env:USERPROFILE\.cargo\bin;$env:Path"
$env:TEMP = (New-Item -ItemType Directory -Force -Path ".\out\tmp").FullName
$env:TMP = $env:TEMP

cmake -S . -B out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtRoot" -DMYBASE_BUILD_TESTS=ON
cmake --build out/build/release --target MaintFlow --parallel
.\out\build\release\MaintFlow.exe
```

如需 Debug 构建，将目录改为 `out/build/debug`，构建类型改为 `Debug`。更换 Qt 套件或生成器时，请选用新的构建目录，后续命令也要使用该目录。若不需要核心测试，配置时可设置 `-DMYBASE_BUILD_TESTS=OFF`。

### 核心测试

在上面的 PowerShell 会话中执行以下命令，确保 `PATH` 中优先使用同一套 Qt 的 `bin` 目录，以便加载 Qt Test。

```powershell
cmake --build out/build/release --target MaintFlowCoreTests --parallel
ctest --test-dir out/build/release --output-on-failure
```

部分历史回归用例使用 SQLite，需要 `QSQLITE` 插件。MySQL 多工作站验收步骤见[数据库部署说明](docs/MYSQL.md#7-三台电脑验收清单)。

### Windows 运行库部署

Windows 下每次链接桌面程序或协作服务后，CMake 默认调用[部署脚本](deploy/windows/DeployQt5.cmake)。脚本通过 `Qt5::qmake` 定位同一套 `windeployqt`，按 Debug 或 Release 将运行库和插件放在程序旁。桌面端还会扫描 [QML 资源](src/ui/qml/mybase_workspace.qrc)，部署 Qt Quick 模块、`QtWebEngineProcess.exe`、`resources` 和 `translations`。请保留这些目录的相对位置。已有独立打包流程时，可用 `-DMYBASE_DEPLOY_QT=OFF` 关闭此步骤。

部分 Qt 5 构建直接依赖 zstd 和 OpenSSL。脚本会检查这些依赖，在 Qt 安装目录和已注册的 64 位 MySQL Unicode ODBC 驱动目录中查找。也可用 `-DMYBASE_OPENSSL_BIN="D:/OpenSSL/bin"` 指定包含配套 OpenSSL DLL 的目录。目标电脑仍需安装匹配的 Visual C++ 运行库和所选数据库驱动，使用 ODBC 时还需[配置数据源](docs/MYSQL.md)。

若出现 `QWebEngineView::closeEvent` 入口错误，先核对程序旁的 `Qt5WebEngineWidgets.dll` 与构建所用 Qt 的版本。请在独立构建目录重新链接并部署，避免混用不同版本的 Qt DLL。无需调整系统全局 `PATH`。

## 数据与文件位置

从项目内的构建目录运行时，程序自动定位项目根目录，将运行数据保存在 `.local`。独立部署时默认使用可执行文件旁的 `.local`，该目录需可写。构建产物放在 `out/build`。

**`.local` 已被 Git 忽略，包含敏感文件。** 新克隆的仓库不包含演示库、数据源、证书或登录助手。分发源码和程序包时请排除整个 `.local` 目录。

| 位置 | 用途 |
| --- | --- |
| `.local/client/MyBase/MyBase.ini` | 登录选项、窗口偏好、按工作区和账号隔离的会话与草稿设置 |
| `.local/client/teams` | 按工作区和账号保存的协作离线消息 |
| `.local/server/mybase-collaboration.db` | 独立协作服务的邀请与房间快照 |
| `.local/mysql` | 演示库配置、数据、日志、临时文件和 TLS 证书 |
| `.local/TeamDemo` | 登录助手与 Windows 用户加密的演示凭据 |
| `.local/installers` | MySQL 和 ODBC 安装包与安装日志 |
| `.local/legacy`、`.local/rollback` | 旧业务库、历史缓存和迁移前的停服副本。客户端不自动导入旧库 |
| `.local/tmp`、`.local/exports` | 程序临时目录和默认导出位置 |

MySQL Server 与 ODBC 驱动由 Windows 维护。演示服务和用户数据源使用绝对路径引用配置与证书。**移动项目之前请先停服并备份**，再按[迁移说明](docs/MYSQL.md#已配置的演示环境)更新服务、目录权限和证书路径。迁移副本不能替代定期备份。

## 实时协作服务

仅在多人合写普通笔记时启用。以下示例在同一台电脑上使用回环连接，创建一个有效期为 24 小时的编辑邀请。

1. 在构建客户端时使用的 PowerShell 中单独构建并启动协作服务。

   ```powershell
   cmake --build out/build/release --target MaintFlowCollaborationServer --parallel
   .\out\build\release\MaintFlowCollaborationServer.exe --address 127.0.0.1 --port 8765
   ```

2. 在项目根目录另开一个 PowerShell 窗口，创建房间 `project-notes` 的邀请。明文令牌只在创建时输出一次，请通过可信渠道交付。

   ```powershell
   .\out\build\release\MaintFlowCollaborationServer.exe --create-invite project-notes --role editor --expires-hours 24
   ```

3. 在客户端打开普通笔记，选择“工具 → 实时协作连接”，依次填写 `ws://127.0.0.1:8765`、房间 ID `project-notes`、邀请令牌和显示名称。

两条服务端命令默认使用 `.local/server/mybase-collaboration.db`。如果指定 `--database`，启动服务和管理邀请时都要传入同一个路径。独立协作服务使用 SQLite 保存邀请摘要、角色和房间快照，需单独备份。可通过 `--role read-only` 创建只读邀请，通过 `--revoke-invite <token>` 撤销邀请。

加密笔记不能加入协作。服务端当前使用明文 `ws://`，跨机部署时应通过启用 TLS 的可信反向代理提供 `wss://` 并限制访问范围。

## 验证范围

| 范围 | 已有记录 |
| --- | --- |
| Qt 5.15.19 源码 | 2026 年 12 月 27 日，`src` 下 73 个 C++ 源文件通过 clangd 静态检查 |
| MySQL 演示库 | 3 个账号同时通过 TLS 1.3 读取同一工作区和 9 张表。值班账号在空工单库中执行了 6 条只读查询 |
| 文档协作模块 | 早期版本使用 3 个客户端实例完成 60 轮同位置并发插入和 3 次服务端重启恢复，详见[原始测试记录](docs/benchmarks/README.md) |

新版客户端仍需验证界面交互、带数据的工单翻页及三台独立电脑上的抢单、退回和关闭流程。历史性能数据的版本和测量条件见[优化记录](MaintFlow性能优化过程.md)。

## AI 与数据安全

在“AI 写作”菜单中配置服务商文档提供的完整 HTTPS Chat Completions URL，例如 `https://api.example.com/v1/chat/completions`，然后填写 API Key 并获取模型列表。请求发送前可选择文本范围。使用已解密的加密笔记时，应用会再次要求确认。确认后，所选内容会发送给配置的第三方服务。上下文限制按字符数计算，不等于模型 token 上限。

Windows 上的 AI API Key 由系统凭据管理器保存。业务数据库、备份文件、协作服务端数据库及 AI 供应商收到的内容都应按敏感数据管理。公开问题或日志前，请删除数据库连接信息、API Key、邀请令牌、笔记正文和个人路径等信息。

## 已知限制

- 工单与事件以明文保存在 MySQL 业务库中。加密或删除案例笔记不会加密或删除原工单。客户端校验接单人与复核人，但数据库账号本身没有按岗位划分权限。协作房间的只读角色也不限制独立的数据库访问权限。
- 工作站之间通过共享库轮询工单最新进展。班组动态显示最近 6 条，不能代替完整的工单处理记录。笔记协作服务不推送工单状态。
- AI 上下文裁剪以字符数为单位，不使用模型专属 tokenizer。不同供应商的兼容性需要分别验证。
- PDF 导出基于 Qt 打印流程，渲染期间不能保证立即响应取消。
- 长文档仍有整篇 Markdown 解析路径。
- Windows DPAPI 草稿恢复能力仅适用于支持该机制的平台。其他平台不会持久化正文草稿。
- 根目录当前没有 `LICENSE` 文件。公开 GitHub 仓库前，请按项目所有者的意愿添加许可证。仅公开仓库本身不会自动授予再使用许可。

## 目录结构

```text
src/
  app/                  程序入口、依赖装配与设置
  core/                 领域实体、仓储接口和项目路径
  ui/                   窗口、控件、控制器、展示模型与资源
  services/             工单流转、知识库与文档服务
  infra/                数据库连接、校验与仓储实现
  markdown/             Markdown 解析、语法高亮与 HTML 渲染
  security/             笔记加密、凭据和草稿保护
  collaboration/        协同文档、WebSocket 客户端与服务端
  ai/                   AI 写作服务
deploy/mysql/           团队工作区初始化脚本
deploy/windows/         Qt 5 运行库部署脚本
tests/                  核心测试及性能测量工具
docs/                   使用说明、架构、部署与测试记录
CMakeLists.txt          构建目标、依赖与部署选项
```
