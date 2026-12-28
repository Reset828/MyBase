# 维序 MaintFlow 架构规范

本文档记录 2026-12 重构后的目录职责、允许的依赖方向与新增功能的放置示例。行为层面的功能说明见 `LOCAL_FEATURES.md`。

## 目录职责

| 目录 | 职责 | CMake 目标 |
| --- | --- | --- |
| `src/app/` | 组合根：`ApplicationContext`（依赖装配与初始化时序）、`AppSettings`（本机设置门面）、`main.cpp` | `MaintFlowCore`（AppSettings）、`MaintFlowApp`（ApplicationContext） |
| `src/core/entities/` | 领域实体与跨模块值对象：`Note`、`Tag`、`SearchResult`、`WorkOrder`、`WorkEvent`、`WorkOverviewData`、`WorkHandover`、`NoteListItem`、`NoteTemplate`、`NoteBookmark`、`NoteRevision` | `MaintFlowCore` |
| `src/core/repositories/` | 仓储端口接口：`IWorkDeskReader`、`IWorkOrderRepository`、`INoteRepository` 等知识库接口、`ITemplateRepository`、`IBookmarkRepository`、`IRevisionRepository`、`ISearchRepository` | `MaintFlowCore` |
| `src/markdown/` | Markdown 解析与 HTML 渲染（regex + 状态机解析器、高亮、渲染器） | `MaintFlowMarkdown` |
| `src/infra/database/` | MySQL 登录、TLS 与工作区校验、错误处理及 `DatabaseManager` 仓储装配 | `MaintFlowInfra` |
| `src/infra/repositories/` | MySQL 业务仓储，覆盖工单与事件、通用笔记/标签/搜索仓储与模板/书签/修订仓储 | `MaintFlowInfra` |
| `src/security/` | AES 加密、口令 KDF、凭据库（Vault/DPAPI）、AI 凭据、草稿保护（SessionState） | `MaintFlowSecurity` |
| `src/services/` | 业务规则：`WorkOrderService`、`NoteManager`、`TagManager`、`SearchEngine`、`TemplateService`、`BookmarkService`、`RevisionService`、`AutoSaveService`、`SessionService`、`DocumentExporter` | `MaintFlowServices` |
| `src/ai/` | AI 写作服务（请求、流式、模型列表） | `MaintFlowAi` |
| `src/collaboration/` | Automerge 共享文档实现（客户端/服务器共用）、协同客户端；服务器入口与 `collaboration_server.cpp` 单独构建 | `MaintFlowCollaboration`、`MaintFlowCollaborationServer` |
| `src/ui/controllers/` | 交互协调器：`MainWindow` 的菜单/面板交互拆分（运维工作台、AI、模板、书签、协作、搜索） | `MaintFlowUI` |
| `src/ui/widgets/` | 复合控件，包括 `WorkDesk`、`WorkOverview`、`WorkOrderBoard`、`WorkOrderDetails`、`NoteBrowser`、`NavigationPane`、`NoteEditor`、`NoteTabManager`、`TagTreeView` | `MaintFlowUI` |
| `src/ui/qml/` | 操作栏、笔记浏览区、欢迎页、可复用按钮、主题与矢量资源 | `MaintFlowUI` |
| `src/ui/models/` | 展示模型：只做数据到界面的映射，不访问仓储和 SQL | `MaintFlowUI` |
| `src/ui/dialogs/` | 模态对话框（回收站、加密笔记、口令等） | `MaintFlowUI` |
| `src/ui/styles/` | 主题样式表 | `MaintFlowUI` |

## 允许的依赖方向

```
MaintFlow → MaintFlowUI → MaintFlowApp
                          ├→ MaintFlowInfra      → MaintFlowCore
                          ├→ MaintFlowServices   → MaintFlowCore, MaintFlowMarkdown, MaintFlowSecurity
                          ├→ MaintFlowAi         → MaintFlowSecurity
                          └→ MaintFlowCollaboration
MaintFlowUI 额外直连：MaintFlowServices / MaintFlowMarkdown / MaintFlowSecurity / MaintFlowCollaboration / MaintFlowAi
MaintFlowCoreTests → MaintFlowApp + MaintFlowUI + MaintFlowMarkdown + MaintFlowSecurity
```

硬性规则：

- 核心层（`MaintFlowCore`）不引入界面、SQL 或 Qt Widgets 依赖。
- 业务层（`MaintFlowServices`）通过仓储接口读写数据，不依赖具体 SQL 驱动。
- 依赖方向单向无环；新增跨模块调用必须落在上述接口边界上。
- 每个目标编译自身源码可使用全部分层目录（保留历史平铺 include），但对下游只公开自己源码所在目录；新增目录需同时更新 `MAINTFLOW_ALL_INCLUDE_DIRS` 与所属目标的 `PUBLIC_INCLUDE_DIRS`。

## 命名约定

- 业务规则类用 `Service`（`WorkOrderService`、`TemplateService`、`AutoSaveService`）。
- 交互协调类用 `Controller`（`AiMenuController`、`SearchController`）。
- 数据存取实现类用 `Repository`（`SqlNoteRepository`），端口接口用 `I` 前缀（`IBookmarkRepository`）。
- 管理多个对象生命周期的类保留 `Manager`（`NoteManager`、`TagManager`、`DatabaseManager`）。

## 接口约定

- 直接方法调用表达操作请求；信号槽用于跨对象状态通知（如 `noteListChanged`、`tabContentChanged`）。
- 异步接口（`searchWithStatusAsync` 返回 `QFuture<SearchOutcome>`）由调用方持有 `QFutureWatcher`，通过递增请求 ID 做过期响应丢弃，区分查询失败和没有命中，窗口关闭前调用 `shutdown()` 等待后台任务结束。
- UI 交互回调通过构造函数注入 `std::function`（当前编辑器、状态栏消息、打开笔记等），控制器不持有 `MainWindow` 内部状态。
- `MainWindow` 用共享的 `QQmlEngine` 和 `QQuickWidget` 嵌入工作区视图。QML 通过信号请求操作，菜单与操作栏共用 `QAction`。欢迎页和笔记标签页由 `QStackedWidget` 切换，欢迎页不进入会话快照。
- `NoteBrowser` 把普通列表和搜索结果模型提供给 QML。两者都公开 `title`、`timestamp`、`detail`，行号由视图传回 C++，笔记 ID 通过 `Qt::UserRole` 解析。搜索调度仍由 `SearchController` 负责。QML 不访问服务、仓储或编辑器正文。

## 共享数据与检索

- 桌面程序使用 Qt 5.15。登录窗口只接受 MySQL 原生驱动或预配置的 MySQL Unicode 数据源。主连接检查 TLS、工作区标识、版本和实际账号。连接失败时返回登录窗口，旧工作区文件保持原状。
- `ApplicationContext` 在连接成功后创建标签索引，按工作区 UUID 和登录账号隔离草稿、上次标签页与离线协作队列。工单服务使用已核对的登录名。实时协作服务单独管理邀请与房间快照。
- 业务层把原始关键词传给 `ISearchRepository`。`MySqlSearchRepository` 在工作线程独立打开、核对及释放连接。可用时用 ngram 预筛选，始终核对完整关键词。无法安全预筛选时保留字面匹配，单字检索可能扫描更多记录。
- 笔记列表以一次左连接读取元数据与标签。打开普通笔记时记录版本，保存时以版本号约束更新。触发器增加版本并保留修订。冲突草稿可保留或经确认另存，刷新团队列表不替换已打开的正文。
- 旧库初始化、迁移、备份、恢复和 FTS5 仓储只链接到历史回归与列表基准目标。桌面端无需安装 SQLite 业务库。部署方式见 [MySQL 指南](MYSQL.md)。

## 运维工作台的读取与交互

- `MainWindow` 负责工作区切换、保存检查和快捷键。`WorkDesk` 用 `QStackedWidget` 切换 `WorkOverview` 与 `WorkOrderBoard`，负责页面刷新、错误提示和动态跳转。无待恢复的文档时，延迟到打开知识库再加载笔记列表。后台检测到新归档时，先标记知识库需要更新。
- `ApplicationContext` 注入只读接口 `IWorkDeskReader`。`WorkDeskController` 通过 `QtConcurrent` 调用接口，`QFutureWatcher` 在界面线程接收结果。一次只执行一个请求，繁忙时仅保留最后一个待处理请求。切页、输入防抖、开始编辑和隐藏工作台都会让过期结果失效。
- `MySqlWorkDeskReader` 在工作线程打开独立的命名连接，核对登录名、TLS 和工作区 UUID。在一个只读事务中读取当前页面需要的计数、工单、历史与动态，按值返回结果后释放连接。写入、参考旧单和交接班清单仍走原有业务服务。
- `WorkOrderListModel` 以工单 ID 为键，按页增删、移动或更新数据。列表和处理时间轴使用 `QStyledItemDelegate`。若单独加载的详情版本与列表不同，先重新读取队列，再恢复工单操作。分页每次最多读取 50 条，目标工单不在当前页时再查询它在当前筛选中的排名。
- 工单动态使用 15 秒定时轮询，以最近一次成功读取的最大事件 ID 作为提示依据。首帧不提示历史消息，隐藏期间不轮询。该提示只覆盖最近六条记录中的新动态，完整审计记录由工单详情提供。

## 项目数据目录

`ProjectPaths` 从程序所在目录向上查找项目根目录。开发环境使用项目内 `.local`，独立部署时使用可执行文件旁的 `.local`。启动时先设置进程临时目录，再将客户端 `QSettings` 定向至项目内 INI 文件。首次启动只迁移白名单内的注册表项，保留 INI 中已有值。预览使用不持久化的 WebEngine 配置。目录与维护边界见 [项目说明](../README.md#当前演示环境)。

## 工单与案例的写入边界

- `ApplicationContext` 将 `DatabaseManager` 提供的工单仓储接口注入 `WorkOrderService`。表单采集输入，服务校验字段、来源、当前状态、版本和复核人，并生成事件及归档正文。
- `SqlWorkOrderRepository` 在一个事务中保存工单和事件。验证关闭时也用同一连接插入普通笔记，由 InnoDB 维护全文索引。更新语句检查原版本并拒绝改写已关闭工单，任一步失败时整笔回滚。原工单与其派生的笔记各自保留，详情查询只关联可打开的普通笔记 ID。
- `WorkOrderBoard` 协调列表、详情和表单。主窗口使用独立页面切换工单与笔记，在归档后下次进入知识库时刷新列表和当前搜索。工单页不占用笔记标签索引，不写入笔记会话快照。
- 交接班查询用一条 SQL 取出未关闭工单及各自最近一次事件，按同一张工单的事件自增 ID 确定先后。服务生成 Markdown，用户预览确认后通过 `NoteManager` 创建普通笔记。该操作不改变工单状态。

## 新增功能放置示例

以"添加高亮收藏功能"为例：

1. 数据结构 `HighlightRecord` 放入 `src/core/entities/highlight.h`。
2. 读写接口 `IHighlightRepository` 放入 `src/core/repositories/highlightrepository.h`。
3. SQL 实现放入 `src/infra/repositories/sqlhighlightrepository.{h,cpp}`，并在 `DatabaseManager` 聚合暴露访问器。
4. 业务规则（去重、排序）放入 `src/services/highlightservice.{h,cpp}`。
5. 菜单/对话框交互放入 `src/ui/controllers/highlightcontroller.{h,cpp}`，在 `MainWindow::createControllers()` 组装；展示模型（如有）放入 `src/ui/models/`。
6. 在 `ApplicationContext` 中构造服务并注入；`main.cpp` 的组装顺序不变。
7. 注册到 CMake 对应目标；规范检查点：服务不包含 SQL 字符串、控制器不包含业务校验、模型不访问仓储。
