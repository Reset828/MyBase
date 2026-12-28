# 维序 MaintFlow 共享 MySQL 数据库部署与维护

值班员、维修人员和复核人分别在自己的电脑上运行维序客户端，连接同一个 MySQL 8.4 数据库。团队共享工单、处理记录、案例笔记、标签、书签、修订和模板。每人使用单独的数据库账号。客户端核对登录名与 MySQL 实际认证账号，并将登录名写入工单处理记录。请在受控内网或专用网络部署，限制可访问数据库的客户端地址。

**验证范围**　2026 年 12 月 27 日，使用 MySQL 8.4.13 和 64 位 MySQL Unicode ODBC 26.10 完成数据库部署验证。三个独立账号同时建立 TLS 1.3 连接，读取到相同的工作区标识和 9 张表，中文查询、全文查询及事务开启与回滚均成功。演示实例只监听回环地址。Qt 客户端工单流转和三台电脑的跨机验收仍待执行，步骤见第 7 节。

## 已配置的演示环境

现有演示库已经初始化，**无需再次执行建表脚本**。使用创建演示账号的 Windows 用户打开项目中的 `.local\TeamDemo\MaintFlow-Login.cmd`，选择对应岗位复制密码。登录时选 `QODBC` 和 `MyBaseTeam`，账号分别为 `mybase_duty`、`mybase_tech`、`mybase_review`。粘贴后清空剪贴板。助手与加密凭据仅用于演示，不随软件分发。

| 项目 | 实际配置 |
| --- | --- |
| Windows 服务 | `MyBaseMySQL84`，自动启动，仅监听 `127.0.0.1:3306` |
| 配置与数据 | `.local/mysql/my.ini`、`.local/mysql/data`、`.local/mysql/temp` |
| 证书 | `.local/mysql/tls`，用户 DSN 校验 `ca.pem` 和服务器身份 |
| 迁移前副本 | `.local/rollback/mysql84`，含当时的路径配置，仅供恢复参考 |
| 旧库及安装材料 | `.local/legacy`、`.local/installers` |

MySQL Server 和 ODBC 驱动由 Windows 安装程序维护。服务启动参数和用户 DSN 使用绝对路径。**迁移整个项目时，先停服并备份，修改服务引用的配置路径、配置内各目录及 DSN 的 CA 路径，恢复服务账号对数据目录和临时目录的写入权限，再启动并验证。** 不要直接替换运行中的数据目录，也不要复制包含凭据或私钥的整个 `.local` 给其他成员。

## 1. 管理员初始化一个空库

下文使用示例库名 `mybase_team` 与主机名 `db.example.com`。请替换为现场配置，主机名需与服务器证书匹配。先配置服务器证书、受信任的 CA 和安全传输要求。下方命令中的 CA 路径请替换为所连接服务器的可信证书路径。用有权限的管理员账号连接服务器，单独创建一个新库。

```sql
CREATE DATABASE mybase_team CHARACTER SET utf8mb4 COLLATE utf8mb4_0900_ai_ci;
```

由管理员在项目根目录打开 Windows **命令提示符（cmd.exe）**，使用 MySQL 命令行客户端批量执行 [schema.sql](../deploy/mysql/schema.sql)。以下命令交互提示输入密码。请按实际情况调整 CA 文件路径。

```bat
mysql.exe --host=db.example.com --port=3306 --user=mybase_installer --password --ssl-mode=VERIFY_IDENTITY --ssl-ca=".\.local\mysql\tls\ca.pem" --default-character-set=utf8mb4 --database=mybase_team < deploy\mysql\schema.sql
```

- 安装账号应能看到该库的全部表，并具备建表、建索引、外键引用、创建临时表、创建触发器及相应数据读写权限。若服务器限制触发器创建，请交由数据库管理员处理。
- 脚本先用临时表检查目标库是否已有表或视图。遇错立即停止，不要添加 `--force`。建表操作会隐式提交。中途失败时保留现场，确认错误原因后换用新空库重试，避免覆盖已有数据。
- 触发器 `notes_revision_before_update` 在笔记写入时递增版本号，保存普通笔记的旧正文，并在转为加密笔记时清除旧的明文修订。保留触发器定义者账号及其在 `notes` 上的 `TRIGGER`、`SELECT`、`UPDATE` 和在 `note_revisions` 上的 `SELECT`、`INSERT`、`DELETE` 权限。

在目标库执行以下查询。应看到一条 `id = 1`、`version = 1` 且含工作区 UUID 的记录，以及上述触发器和 `ft_notes` 全文索引。采用默认停用词配置时，初始化脚本将建索引时的 `ngram_token_size` 记录到 `indexed_token_size`。值为 `0` 表示检索时跳过全文预筛选。工作区标识在脚本最后生成，请勿手工补写来跳过初始化。

```sql
SELECT DATABASE(), id, version, workspace_id, indexed_token_size,
       @@GLOBAL.ngram_token_size AS server_token_size FROM mybase_schema;
SHOW TRIGGERS LIKE 'notes';
SHOW INDEX FROM notes WHERE Key_name = 'ft_notes';
```

## 2. 为客户端授权

为每位使用者创建独立的受限账号，限定连接来源并要求 TLS。以下示例假定管理员已创建 `'mybase_a'@'192.0.2.21'`。按实际库名、账号和来源地址逐一授权，勿向客户端分发安装账号。

```sql
GRANT SELECT ON mybase_team.mybase_schema TO 'mybase_a'@'192.0.2.21';
GRANT SELECT ON mybase_team.note_revisions TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT ON mybase_team.work_order_events TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE ON mybase_team.work_orders TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE, DELETE ON mybase_team.notes TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE, DELETE ON mybase_team.tags TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE, DELETE ON mybase_team.note_tags TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE, DELETE ON mybase_team.note_templates TO 'mybase_a'@'192.0.2.21';
GRANT SELECT, INSERT, UPDATE, DELETE ON mybase_team.bookmarks TO 'mybase_a'@'192.0.2.21';
```

这些权限允许访问整个团队的数据。应用层的接单、复核和关闭规则无法阻止持有数据库凭据的人员直接修改有写权限的表。工单和处理记录按明文保存，加密案例笔记不会加密原工单。

## 3. 每台电脑配置一种连接方式

Qt SQL 插件需与程序的 Qt 版本、编译工具链、位数和构建类型匹配。Windows 发布包通常将插件放在应用目录下的 `sqldrivers` 中。请为主连接、工作台的后台读取和知识库检索预留独立的数据库连接数。

| 连接方式 | 客户端准备 | 登录时填写 |
| --- | --- | --- |
| MySQL Unicode 数据源（QODBC） | 安装 Qt ODBC 插件和相同位数的 MySQL Connector/ODBC Unicode 驱动。在 Windows ODBC 数据源管理器中配置服务器、端口和默认数据库 | “数据源”只填名称，如 `MyBaseTeam`。另填账号和密码，含分号的密码请使用原生驱动 |
| MySQL 原生驱动（QMYSQL） | 部署 Qt MySQL 插件和兼容的 MySQL 客户端动态库及依赖 | 服务器域名、端口（默认 `3306`）、数据库名、账号和密码 |

Windows x64 工作站使用 QODBC 时，先确认程序旁有 `sqldrivers\qsqlodbc.dll`，再打开“ODBC 数据源(64 位)”。在“驱动程序”中确认已注册 `MySQL ODBC … Unicode Driver`。在“用户 DSN”或“系统 DSN”中添加该驱动的数据源，填写团队服务器、端口和库名，按下文配置证书。保存时不写入个人密码。维序登录框的“数据源”填写刚创建的 DSN 名称。

建议优先采用能明确配置证书验证的 Unicode DSN。设置 `FOUND_ROWS=1`，让更新操作返回匹配行数。禁用自动重连，避免连接中断后事务状态丢失。配置受信任的 CA 文件（`SSLCA`）和主机名验证（`SSLMODE=VERIFY_IDENTITY`），并在数据源管理器中验证连接。请勿在数据源名称中粘贴 `DSN=...`、分号分隔的连接串或密码。

登录界面要求 TLS，客户端会检查当前会话的 `Ssl_cipher`。该值非空只能说明传输已加密，服务器身份仍需由驱动验证。使用 QMYSQL 时也要确认客户端库实际验证 CA 和主机名。若无法在所用驱动中配置并确认这一点，改用完成上述配置的 Unicode DSN。

## 4. 登录共享库与保留旧数据

桌面端只连接共享 MySQL。启动维序后选择连接方式，填写上表中的连接信息和账号密码。程序记住成功使用的连接信息和账号，密码只用于本次运行。连接失败时请检查服务器和客户端配置，恢复连接后再访问业务数据。

其他工作站升级时应单独归档原有 SQLite 文件。新版桌面端不会打开、上传或自动导入其中的数据。升级前请备份旧库。如需迁移历史数据，另行核对编号、标签关系、修订及工单关联后再安排导入。

团队成员可以刷新查看同一工单。多人同时编辑同一篇 Markdown 文档仍需另行配置 [协作服务](../README.md#实时协作服务)。独立的 `MaintFlowCollaborationServer` 继续使用 SQLite 保存协作快照，需要单独备份。

## 5. 备份与故障处理

共享库由数据库管理员统一备份和恢复。下面的逻辑备份示例使用专用账号，将文件写入已存在、受访问控制的目录。每次使用新的文件名，检查命令退出状态并定期演练恢复。

```bat
mysqldump.exe --host=db.example.com --port=3306 --user=mybase_backup --password --ssl-mode=VERIFY_IDENTITY --ssl-ca=".\.local\mysql\tls\ca.pem" --single-transaction --triggers --no-tablespaces --set-gtid-purged=OFF --result-file=".\.local\backups\mybase_team_001.sql" mybase_team
```

备份期间避免变更表结构。恢复时先暂停写入，保留现状备份，在隔离空库中还原完整转储。完整转储包含建表语句，无需预先执行初始化脚本。核对工作区标识、触发器定义者及权限、全文索引、关键工单与关联笔记后，再安排客户端切换。恢复副本与原库可能具有相同的工作区标识，请避免客户端同时向两边写入。

| 现象 | 处理 |
| --- | --- |
| 找不到驱动或数据源 | 核对 Qt 插件及依赖、进程与 ODBC 驱动位数、DSN 名称和当前 Windows 用户的可见范围 |
| TLS 或证书错误 | 检查 CA 链、证书有效期、主机名和服务器加密配置。不要关闭验证来连接业务库 |
| 无法识别工作区 | 核对实际选中的数据库、`mybase_schema` 记录和账号读取权限，检查初始化日志 |
| 工单已变更或笔记保存冲突 | 先保留自己的未保存内容，刷新后对照最新版本，再决定如何合并或提交 |
| 提交时断线 | 重新登录并核对工单、处理记录及归档案例，确认上次提交的结果后再操作，避免重复报障 |

## 6. 维护中文全文索引

检索时，客户端会在分词长度和停用词配置可确认时使用 `ft_notes` 缩小候选范围，再用 `LOCATE` 逐词核对标题及未加密正文。如果配置未知、记录的分词长度与服务器不一致，或查询词无法生成可靠的索引词，客户端会跳过全文预筛选，直接用 `LOCATE` 核对。此时扫描范围可能增大，全文索引仍用于相关性排序，请保留该索引。

调整 `ngram_token_size` 或停用词配置时，请管理员在维护窗口完成以下操作。

1. 暂停客户端访问并备份数据库。调整配置并让它生效，重新连接后核对服务器实际使用的分词长度和停用词配置。
2. 在目标库按初始化脚本中的定义重建 `notes` 表上的 `ft_notes` 全文索引，保留 `(title, content) WITH PARSER ngram`。
3. 确认索引重建成功后，更新 `mybase_schema` 中 `id = 1` 的 `indexed_token_size`。采用默认停用词配置时填写当前 `@@GLOBAL.ngram_token_size`。自定义停用词或无法确认配置时填写 `0`。保持工作区 UUID 与版本号不变。若重建失败，停止操作并排查原因，勿提前修改标记。
4. 重复第 1 节的查询，确认索引与配置一致。重新登录客户端，用已有的中文案例、故障码和单字分别检查命中结果，再恢复正常访问。

## 7. 三台电脑验收清单

为 A、B、C 分配三个独立账号并使用独立的验收库，分别记录三台电脑的客户端版本、连接方式、时间、工单号和实际结果。以下是待执行的验收场景。跨机前请配置可从受控网络访问的团队实例，演示库的回环地址无法供其他机器访问。

1. A 登记设备 `AC-03`、故障码 `E104`。B、C 刷新并打开同一张待接单工单。
2. C 关闭自动刷新。B 接单，C 在未刷新的旧页面尝试接单。预期只成功一次，刷新后负责人和处理记录一致。
3. B 提交复核，先检查 B 无法自行验收，再由 C 退回并填写原因。B 补充后重新提交，由 C 复核关闭。预期三端刷新后状态一致，历史保留退回原因，交接清单移除该单，只生成一篇关联案例。
4. A 检索 `E104`，打开案例核对中文正文。B、C 分别打开同一普通笔记，在未加入实时协作的情况下依次保存不同修改。预期旧版本提交被拒绝，先保存的内容仍可读取。
