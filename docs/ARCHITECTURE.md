# MyBase 架构规范

本文档记录 2026-12 重构后的目录职责、允许的依赖方向与新增功能的放置示例。行为层面的功能说明见 `LOCAL_FEATURES.md`。

## 目录职责

| 目录 | 职责 | CMake 目标 |
| --- | --- | --- |
| `src/app/` | 组合根：`ApplicationContext`（依赖装配与初始化时序）、`AppSettings`（本机设置门面）、`main.cpp` | `MyBaseCore`（AppSettings）、`MyBaseApp`（ApplicationContext） |
| `src/core/entities/` | 领域实体与跨模块值对象：`Note`、`Tag`、`SearchResult`、`NoteListItem`、`NoteTemplate`、`NoteBookmark`、`NoteRevision` | `MyBaseCore` |
| `src/core/repositories/` | 仓储端口接口：`INoteRepository` 等知识库接口、`ITemplateRepository`、`IBookmarkRepository`、`IRevisionRepository`、`ISearchRepository` | `MyBaseCore` |
| `src/markdown/` | Markdown 解析与 HTML 渲染（regex + 状态机解析器、高亮、渲染器） | `MyBaseMarkdown` |
| `src/infra/database/` | 数据库初始化、schema 迁移、错误处理与 `DatabaseManager` 聚合根 | `MyBaseInfra` |
| `src/infra/repositories/` | SQLite 仓储实现：通用笔记/标签/搜索仓储与模板/书签/修订仓储 | `MyBaseInfra` |
| `src/security/` | AES 加密、口令 KDF、凭据库（Vault/DPAPI）、AI 凭据、草稿保护（SessionState） | `MyBaseSecurity` |
| `src/services/` | 业务规则：`NoteManager`、`TagManager`、`SearchEngine`、`TemplateService`、`BookmarkService`、`RevisionService`、`AutoSaveService`、`SessionService`、`DocumentExporter` | `MyBaseServices` |
| `src/ai/` | AI 写作服务（请求、流式、模型列表） | `MyBaseAi` |
| `src/collaboration/` | Automerge 共享文档实现（客户端/服务器共用）、协同客户端；服务器入口与 `collaboration_server.cpp` 单独构建 | `MyBaseCollaboration`、`MyBaseCollaborationServer` |
| `src/ui/controllers/` | 交互协调器：`MainWindow` 的菜单/面板交互拆分（AI、模板、书签、协作、搜索） | `MyBaseUI` |
| `src/ui/widgets/` | 复合控件：`NoteEditor`、`NoteTabManager`、`TagTreeView` | `MyBaseUI` |
| `src/ui/models/` | 展示模型：只做数据到界面的映射，不访问仓储和 SQL | `MyBaseUI` |
| `src/ui/dialogs/` | 模态对话框（回收站、加密笔记、口令等） | `MyBaseUI` |
| `src/ui/styles/` | 主题样式表 | `MyBaseUI` |

## 允许的依赖方向

```
MyBase → MyBaseUI → MyBaseApp
                      ├→ MyBaseInfra      → MyBaseCore
                      ├→ MyBaseServices   → MyBaseCore, MyBaseMarkdown, MyBaseSecurity
                      ├→ MyBaseAi         → MyBaseSecurity
                      └→ MyBaseCollaboration
MyBaseUI 额外直连：MyBaseServices / MyBaseMarkdown / MyBaseSecurity / MyBaseCollaboration / MyBaseAi
MyBaseCoreTests → MyBaseApp + MyBaseUI + MyBaseMarkdown + MyBaseSecurity
```

硬性规则：

- 核心层（`MyBaseCore`）不引入界面、SQL 或 Qt Widgets 依赖。
- 业务层（`MyBaseServices`）只依赖仓储接口，不引用 SQLite 实现。
- 依赖方向单向无环；新增跨模块调用必须落在上述接口边界上。
- 每个目标编译自身源码可使用全部分层目录（保留历史平铺 include），但对下游只公开自己源码所在目录；新增目录需同时更新 `MYBASE_ALL_INCLUDE_DIRS` 与所属目标的 `PUBLIC_INCLUDE_DIRS`。

## 命名约定

- 业务规则类用 `Service`（`TemplateService`、`AutoSaveService`）。
- 交互协调类用 `Controller`（`AiMenuController`、`SearchController`）。
- 数据存取实现类用 `Repository`（`SqliteNoteRepository`），端口接口用 `I` 前缀（`IBookmarkRepository`）。
- 管理多个对象生命周期的类保留 `Manager`（`NoteManager`、`TagManager`、`DatabaseManager`）。

## 接口约定

- 直接方法调用表达操作请求；信号槽用于跨对象状态通知（如 `noteListChanged`、`tabContentChanged`）。
- 异步接口（`combinedSearchAsync` 返回 `QFuture`）由调用方持有 `QFutureWatcher`，通过递增请求 ID 做过期响应丢弃，窗口关闭前调用 `shutdown()` 等待后台任务结束。
- UI 交互回调通过构造函数注入 `std::function`（当前编辑器、状态栏消息、打开笔记等），控制器不持有 `MainWindow` 内部状态。

## 新增功能放置示例

以"添加高亮收藏功能"为例：

1. 数据结构 `HighlightRecord` 放入 `src/core/entities/highlight.h`。
2. 读写接口 `IHighlightRepository` 放入 `src/core/repositories/highlightrepository.h`。
3. SQL 实现放入 `src/infra/repositories/sqlitehighlightrepository.{h,cpp}`，并在 `DatabaseManager` 聚合暴露访问器。
4. 业务规则（去重、排序）放入 `src/services/highlightservice.{h,cpp}`。
5. 菜单/对话框交互放入 `src/ui/controllers/highlightcontroller.{h,cpp}`，在 `MainWindow::createControllers()` 组装；展示模型（如有）放入 `src/ui/models/`。
6. 在 `ApplicationContext` 中构造服务并注入；`main.cpp` 的组装顺序不变。
7. 注册到 CMake 对应目标；规范检查点：服务不包含 SQL 字符串、控制器不包含业务校验、模型不访问仓储。
