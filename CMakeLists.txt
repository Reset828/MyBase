cmake_minimum_required(VERSION 3.25)

project(MaintFlow VERSION 2.0.0 LANGUAGES C CXX)

# Keep the existing cache switch names for configured IDEs and build scripts.
option(MYBASE_BUILD_TESTS "Build isolated core tests" ON)
option(MYBASE_BUILD_BENCHMARKS "Build standalone performance and collaboration probes" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
if(MSVC)
    add_compile_options(/FS /utf-8)
endif()

find_package(Qt5 5.15 REQUIRED COMPONENTS
    Core Sql Concurrent Gui Widgets WebEngineWidgets PrintSupport Network WebSockets
    Qml Quick QuickWidgets QuickControls2 Svg
)

include(FetchContent)
if(WIN32)
    set(_maintflow_cargo_home "$ENV{CARGO_HOME}")
    if(NOT _maintflow_cargo_home AND DEFINED ENV{USERPROFILE})
        set(_maintflow_cargo_home "$ENV{USERPROFILE}/.cargo")
    endif()

    # Automerge's C wrapper invokes Cargo during the native build. Make the
    # rustup default installation discoverable even when CMake was launched
    # from an IDE that inherited a stale PATH.
    if(_maintflow_cargo_home)
        set(ENV{CARGO_HOME} "${_maintflow_cargo_home}")
        if(EXISTS "${_maintflow_cargo_home}/bin")
            set(ENV{PATH} "${_maintflow_cargo_home}/bin;$ENV{PATH}")
        endif()
    endif()

    find_program(CARGO_CMD NAMES cargo cargo.exe
        HINTS "${_maintflow_cargo_home}/bin"
        DOC "Cargo executable required by Automerge C")
    find_program(RUSTC_CMD NAMES rustc rustc.exe
        HINTS "${_maintflow_cargo_home}/bin"
        DOC "Rust compiler required by Automerge C")
    if(NOT CARGO_CMD OR NOT RUSTC_CMD)
        message(FATAL_ERROR
            "Automerge requires the Rust toolchain. Install rustup with the nightly toolchain and rust-src component, "
            "then reconfigure. On Windows, the default Cargo location is %USERPROFILE%\\.cargo\\bin.")
    endif()
endif()
set(BUILD_TESTING OFF CACHE BOOL "Disable Automerge C upstream tests" FORCE)
set(UTF32_INDEXING ON CACHE BOOL "Use Unicode scalar indexing in Automerge text" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build Automerge C wrapper as static" FORCE)
FetchContent_Declare(
    automerge_c
    GIT_REPOSITORY https://github.com/automerge/automerge.git
    GIT_TAG 5bae7757ef7b92c8cd6850def388f22767305ccb
    SOURCE_SUBDIR rust/automerge-c
    GIT_SHALLOW FALSE
)
FetchContent_MakeAvailable(automerge_c)
if(WIN32)
    # Rust std uses WaitOnAddress/WakeByAddress APIs on Windows.
    target_link_libraries(automerge INTERFACE synchronization)
endif()
if(NOT WIN32)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
endif()

# ---------------------------------------------------------------------------
# 模块依赖方向（单向，无环）：
#   MaintFlowCore        实体、公共数据类型、仓储接口、设置门面
#   MaintFlowMarkdown    Markdown 解析与渲染
#   MaintFlowSecurity    加密、KDF、凭据库、草稿保护
#   MaintFlowInfra       MySQL 业务仓储实现（依赖 Core）
#   MaintFlowServices    业务服务（依赖 Core/Markdown/Security）
#   MaintFlowAi          AI 写作服务（依赖 Security）
#   MaintFlowCollaboration 协同编辑客户端与共享文档实现（客户端/服务器共用）
#   MaintFlowApp         组合根 ApplicationContext（依赖 Infra/Services/Ai/Collaboration）
#   MaintFlowUI          窗口、控制器、控件、展示模型（依赖 App/Services/Markdown/...）
# 每个目标编译自身源码时可使用全部分层目录（保持历史平铺 include），
# 但只对自己公开其源码所在目录，其余 include 路径一律 PRIVATE。
# ---------------------------------------------------------------------------
set(MAINTFLOW_ALL_INCLUDE_DIRS
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/app"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/core/entities"
    "${CMAKE_SOURCE_DIR}/src/core/repositories"
    "${CMAKE_SOURCE_DIR}/src/markdown"
    "${CMAKE_SOURCE_DIR}/src/infra"
    "${CMAKE_SOURCE_DIR}/src/infra/database"
    "${CMAKE_SOURCE_DIR}/src/infra/repositories"
    "${CMAKE_SOURCE_DIR}/src/security"
    "${CMAKE_SOURCE_DIR}/src/services"
    "${CMAKE_SOURCE_DIR}/src/ai"
    "${CMAKE_SOURCE_DIR}/src/ui"
    "${CMAKE_SOURCE_DIR}/src/ui/controllers"
    "${CMAKE_SOURCE_DIR}/src/ui/models"
    "${CMAKE_SOURCE_DIR}/src/ui/widgets"
    "${CMAKE_SOURCE_DIR}/src/ui/dialogs"
    "${CMAKE_SOURCE_DIR}/src/ui/styles"
)

function(maintflow_library NAME)
    cmake_parse_arguments(ARG "" "" "PUBLIC_INCLUDE_DIRS;SOURCES;LIBS" ${ARGN})
    add_library(${NAME} STATIC ${ARG_SOURCES})
    target_include_directories(${NAME} PUBLIC ${ARG_PUBLIC_INCLUDE_DIRS})
    target_include_directories(${NAME} PRIVATE ${MAINTFLOW_ALL_INCLUDE_DIRS})
    target_link_libraries(${NAME} PUBLIC ${ARG_LIBS})
endfunction()

# ---- MaintFlowCore: entities, shared value types, repository interfaces, settings ----
maintflow_library(MaintFlowCore
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/app"
        "${CMAKE_SOURCE_DIR}/src/core"
        "${CMAKE_SOURCE_DIR}/src/core/entities"
        "${CMAKE_SOURCE_DIR}/src/core/repositories"
    SOURCES
        src/app/appsettings.cpp
        src/app/appsettings.h
        src/core/note.cpp
        src/core/note.h
        src/core/projectpaths.h
        src/core/tag.cpp
        src/core/tag.h
        src/core/repositories.h
        src/core/searchresult.h
        src/core/entities/noteentry.h
        src/core/entities/notetemplate.h
        src/core/entities/bookmark.h
        src/core/entities/revision.h
        src/core/entities/workorder.h
        src/core/entities/workoverviewdata.h
        src/core/repositories/workdeskreader.h
        src/core/repositories/templaterepository.h
        src/core/repositories/bookmarkrepository.h
        src/core/repositories/revisionrepository.h
        src/core/repositories/workorderrepository.h
    LIBS Qt5::Core
)

# ---- MaintFlowMarkdown: markdown parsing and rendering ----
maintflow_library(MaintFlowMarkdown
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/markdown"
    SOURCES
        src/markdown/markdownparser.cpp
        src/markdown/markdownparser.h
        src/markdown/markdownblock.h
        src/markdown/markdownhtmlrenderer.cpp
        src/markdown/markdownhtmlrenderer.h
        src/markdown/markdownhighlighter.cpp
        src/markdown/markdownhighlighter.h
    LIBS Qt5::Core Qt5::Gui
)

# ---- MaintFlowSecurity: crypto, KDF, vault, draft protection ----
maintflow_library(MaintFlowSecurity
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/security"
    SOURCES
        src/security/aescrypto.cpp
        src/security/aescrypto.h
        src/security/passwordkdf.cpp
        src/security/passwordkdf.h
        src/security/vaultmanager.cpp
        src/security/vaultmanager.h
        src/security/vaultcredentialstore.cpp
        src/security/vaultcredentialstore.h
        src/security/aicredentials.cpp
        src/security/aicredentials.h
        src/security/sessionstate.cpp
        src/security/sessionstate.h
    LIBS Qt5::Core
)
if(WIN32)
    target_link_libraries(MaintFlowSecurity PUBLIC bcrypt advapi32 crypt32)
else()
    target_link_libraries(MaintFlowSecurity PUBLIC OpenSSL::Crypto)
endif()

# ---- MaintFlowInfra: shared MySQL repositories ----
maintflow_library(MaintFlowInfra
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/infra/database"
        "${CMAKE_SOURCE_DIR}/src/infra/repositories"
    SOURCES
        src/infra/database/databasemanager.cpp
        src/infra/database/databasemanager.h
        src/infra/database/mysqlsettings.h
        src/infra/database/mysqlsettings.cpp
        src/infra/repositories/mysqlsearchrepository.h
        src/infra/repositories/mysqlsearchrepository.cpp
        src/infra/database/databasesqlhelpers.h
        src/infra/database/databaseerrorhandler.cpp
        src/infra/database/databaseerrorhandler.h
        src/infra/repositories/sqlrepositories.h
        src/infra/repositories/sqlnoterepository.cpp
        src/infra/repositories/sqltagrepository.cpp
        src/infra/repositories/sqlnotetagrepository.cpp
        src/infra/repositories/sqltemplaterepository.cpp
        src/infra/repositories/sqltemplaterepository.h
        src/infra/repositories/sqlbookmarkrepository.cpp
        src/infra/repositories/sqlbookmarkrepository.h
        src/infra/repositories/sqlrevisionrepository.cpp
        src/infra/repositories/sqlrevisionrepository.h
        src/infra/repositories/sqlworkorderrepository.cpp
        src/infra/repositories/sqlworkorderrepository.h
        src/infra/repositories/mysqlworkdeskreader.cpp
        src/infra/repositories/mysqlworkdeskreader.h
    LIBS MaintFlowCore Qt5::Sql
)

# ---- MaintFlowServices: business services ----
maintflow_library(MaintFlowServices
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/services"
    SOURCES
        src/services/notemanager.cpp
        src/services/notemanager.h
        src/services/tagmanager.cpp
        src/services/tagmanager.h
        src/services/searchengine.cpp
        src/services/searchengine.h
        src/services/templateservice.cpp
        src/services/templateservice.h
        src/services/bookmarkservice.cpp
        src/services/bookmarkservice.h
        src/services/revisionservice.cpp
        src/services/revisionservice.h
        src/services/workorderservice.cpp
        src/services/workorderservice.h
        src/services/autosaveservice.cpp
        src/services/autosaveservice.h
        src/services/sessionservice.cpp
        src/services/sessionservice.h
        src/services/contentdelivery.cpp
        src/services/contentdelivery.h
    LIBS MaintFlowCore MaintFlowMarkdown MaintFlowSecurity
        Qt5::Core Qt5::Concurrent Qt5::PrintSupport
)

# ---- MaintFlowAi: AI writing service ----
maintflow_library(MaintFlowAi
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/ai"
    SOURCES
        src/ai/aiwritingservice.cpp
        src/ai/aiwritingservice.h
    LIBS MaintFlowSecurity Qt5::Core Qt5::Network
)

# ---- MaintFlowCollaboration: shared document implementation + collaboration client ----
maintflow_library(MaintFlowCollaboration
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/collaboration"
    SOURCES
        src/collaboration/automerge_document.cpp
        src/collaboration/automerge_document.h
        src/collaboration/collaboration_client.cpp
        src/collaboration/collaboration_client.h
    LIBS automerge Qt5::Core Qt5::Network Qt5::WebSockets
)

# ---- MaintFlowApp: composition root (ApplicationContext) ----
maintflow_library(MaintFlowApp
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/app"
    SOURCES
        src/app/applicationcontext.cpp
        src/app/applicationcontext.h
    LIBS MaintFlowCore MaintFlowInfra MaintFlowServices MaintFlowAi MaintFlowCollaboration
)

# ---- MaintFlowUI: windows, controllers, widgets, presentation models ----
maintflow_library(MaintFlowUI
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/ui"
        "${CMAKE_SOURCE_DIR}/src/ui/controllers"
        "${CMAKE_SOURCE_DIR}/src/ui/models"
        "${CMAKE_SOURCE_DIR}/src/ui/widgets"
        "${CMAKE_SOURCE_DIR}/src/ui/dialogs"
        "${CMAKE_SOURCE_DIR}/src/ui/styles"
    SOURCES
        src/ui/qml/mybase_workspace.qrc
        src/ui/mainwindow.cpp
        src/ui/mainwindow.h
        src/ui/controllers/aimenucontroller.cpp
        src/ui/controllers/aimenucontroller.h
        src/ui/controllers/templatecontroller.cpp
        src/ui/controllers/templatecontroller.h
        src/ui/controllers/bookmarkcontroller.cpp
        src/ui/controllers/bookmarkcontroller.h
        src/ui/controllers/collaborationcontroller.cpp
        src/ui/controllers/collaborationcontroller.h
        src/ui/controllers/searchcontroller.cpp
        src/ui/controllers/searchcontroller.h
        src/ui/controllers/workdeskcontroller.cpp
        src/ui/controllers/workdeskcontroller.h
        src/ui/widgets/notebrowser.cpp
        src/ui/widgets/notebrowser.h
        src/ui/widgets/navigationpane.cpp
        src/ui/widgets/navigationpane.h
        src/ui/widgets/workorderboard.cpp
        src/ui/widgets/workorderboard.h
        src/ui/widgets/workdesk.cpp
        src/ui/widgets/workdesk.h
        src/ui/widgets/workoverview.cpp
        src/ui/widgets/workoverview.h
        src/ui/widgets/workorderdetails.cpp
        src/ui/widgets/workorderdetails.h
        src/ui/widgets/noteeditor.cpp
        src/ui/widgets/noteeditor.h
        src/ui/widgets/previewprofile.h
        src/ui/widgets/notetabmanager.cpp
        src/ui/widgets/notetabmanager.h
        src/ui/widgets/tagtreeview.cpp
        src/ui/widgets/tagtreeview.h
        src/ui/dialogs/tagselectiondialog.cpp
        src/ui/dialogs/tagselectiondialog.h
        src/ui/dialogs/workorderform.cpp
        src/ui/dialogs/workorderform.h
        src/ui/dialogs/workspacelogin.cpp
        src/ui/dialogs/workspacelogin.h
        src/ui/dialogs/trashdialog.cpp
        src/ui/dialogs/trashdialog.h
        src/ui/dialogs/passworddialog.cpp
        src/ui/dialogs/passworddialog.h
        src/ui/dialogs/encryptednotesdialog.cpp
        src/ui/dialogs/encryptednotesdialog.h
        src/ui/dialogs/encryptednoteviewdialog.cpp
        src/ui/dialogs/encryptednoteviewdialog.h
        src/ui/styles/themestylesheet.h
        src/ui/models/notelistmodel.cpp
        src/ui/models/notelistmodel.h
        src/ui/models/workorderlistmodel.cpp
        src/ui/models/workorderlistmodel.h
        src/ui/models/searchresultmodel.cpp
        src/ui/models/searchresultmodel.h
        src/ui/models/tagtreemodel.cpp
        src/ui/models/tagtreemodel.h
        src/ui/models/markdownoutlinemodel.cpp
        src/ui/models/markdownoutlinemodel.h
    LIBS MaintFlowApp MaintFlowServices MaintFlowMarkdown MaintFlowSecurity MaintFlowCollaboration MaintFlowAi
        Qt5::Widgets Qt5::WebEngineWidgets Qt5::PrintSupport Qt5::Concurrent
)
target_link_libraries(MaintFlowUI PUBLIC
    Qt5::Qml Qt5::Quick Qt5::QuickWidgets Qt5::QuickControls2 Qt5::Svg
)

# ---- MaintFlowCollaborationServer: standalone server (own entry + server logic) ----
add_executable(MaintFlowCollaborationServer
    src/collaboration/server_main.cpp
    src/collaboration/collaboration_server.cpp
    src/collaboration/collaboration_server.h
)
target_include_directories(MaintFlowCollaborationServer PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/collaboration"
)
target_link_libraries(MaintFlowCollaborationServer PRIVATE MaintFlowCollaboration Qt5::Core Qt5::Sql Qt5::Network Qt5::WebSockets)
if(WIN32)
    target_link_libraries(MaintFlowCollaborationServer PRIVATE bcrypt advapi32)
endif()

# ---- MaintFlow: Qt desktop application (assembly of UI + services + infra) ----
add_executable(MaintFlow
    src/app/main.cpp
)
target_compile_definitions(MaintFlow PRIVATE MAINTFLOW_VERSION="${PROJECT_VERSION}")
target_link_libraries(MaintFlow PRIVATE MaintFlowUI MaintFlowApp
    Qt5::Widgets Qt5::WebEngineWidgets
)
if(MSVC)
    target_compile_options(MaintFlow PRIVATE $<$<NOT:$<CONFIG:Debug>>:/O1> /GS- /sdl-)
endif()

if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
    option(MYBASE_DEPLOY_QT "Deploy the linked Qt runtime beside Windows executables" ON)
    set(MYBASE_OPENSSL_BIN "" CACHE PATH "Directory containing the OpenSSL DLLs required by Qt Network")
    if(MYBASE_DEPLOY_QT)
        function(maintflow_deploy_qt target)
            get_filename_component(tool_dir "${CMAKE_LINKER}" DIRECTORY)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}"
                    "-DAPP=$<TARGET_FILE:${target}>"
                    "-DQT_BIN=$<TARGET_FILE_DIR:Qt5::qmake>"
                    "-DQT_DEBUG=$<CONFIG:Debug>"
                    "-DQML_DIR=${ARGV1}"
                    "-DOPENSSL_BIN=${MYBASE_OPENSSL_BIN}"
                    "-DTOOL_DIR=${tool_dir}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/deploy/windows/DeployQt5.cmake"
                COMMENT "Deploying Qt 5 runtime for ${target}"
                VERBATIM)
        endfunction()
        maintflow_deploy_qt(MaintFlow "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml")
        maintflow_deploy_qt(MaintFlowCollaborationServer)
    endif()
endif()

# The desktop has no personal workspace. Only legacy test targets open SQLite business data.
set(MAINTFLOW_SQLITE_FIXTURE
    "${CMAKE_SOURCE_DIR}/src/infra/database/sqlitefixture.cpp"
    "${CMAKE_SOURCE_DIR}/src/infra/database/databaseschema.cpp"
    "${CMAKE_SOURCE_DIR}/src/infra/repositories/sqlitesearchrepository.cpp"
    "${CMAKE_SOURCE_DIR}/src/app/legacyworkspace.cpp"
)

if(MYBASE_BUILD_TESTS)
    enable_testing()
    find_package(Qt5 REQUIRED COMPONENTS Test)

    add_executable(MaintFlowCoreTests
        tests/test_core.cpp
        ${MAINTFLOW_SQLITE_FIXTURE}
    )
    target_include_directories(MaintFlowCoreTests PRIVATE ${MAINTFLOW_ALL_INCLUDE_DIRS})
    target_link_libraries(MaintFlowCoreTests PRIVATE MaintFlowApp MaintFlowUI MaintFlowMarkdown MaintFlowSecurity Qt5::Test)
    add_test(NAME MaintFlowCoreTests COMMAND MaintFlowCoreTests)
endif()

if(MYBASE_BUILD_BENCHMARKS)
    add_subdirectory(tests/benchmarks)
endif()
