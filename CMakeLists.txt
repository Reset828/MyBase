cmake_minimum_required(VERSION 3.25)

project(MyBase VERSION 2.0.0 LANGUAGES C CXX)

option(MYBASE_BUILD_TESTS "Build isolated core tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
add_compile_options(/FS)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Sql Concurrent Gui Widgets WebEngineWidgets PrintSupport Network WebSockets)

include(FetchContent)
if(WIN32)
    set(_mybase_cargo_home "$ENV{CARGO_HOME}")
    if(NOT _mybase_cargo_home AND DEFINED ENV{USERPROFILE})
        set(_mybase_cargo_home "$ENV{USERPROFILE}/.cargo")
    endif()

    # Automerge's C wrapper invokes Cargo during the native build. Make the
    # rustup default installation discoverable even when CMake was launched
    # from an IDE that inherited a stale PATH.
    if(_mybase_cargo_home)
        set(ENV{CARGO_HOME} "${_mybase_cargo_home}")
        if(EXISTS "${_mybase_cargo_home}/bin")
            set(ENV{PATH} "${_mybase_cargo_home}/bin;$ENV{PATH}")
        endif()
    endif()

    find_program(CARGO_CMD NAMES cargo cargo.exe
        HINTS "${_mybase_cargo_home}/bin"
        DOC "Cargo executable required by Automerge C")
    find_program(RUSTC_CMD NAMES rustc rustc.exe
        HINTS "${_mybase_cargo_home}/bin"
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
#   MyBaseCore        实体、公共数据类型、仓储接口、设置门面
#   MyBaseMarkdown    Markdown 解析与渲染
#   MyBaseSecurity    加密、KDF、凭据库、草稿保护
#   MyBaseInfra       SQLite 仓储实现（依赖 Core）
#   MyBaseServices    业务服务（依赖 Core/Markdown/Security）
#   MyBaseAi          AI 写作服务（依赖 Security）
#   MyBaseCollaboration 协同编辑客户端与共享文档实现（客户端/服务器共用）
#   MyBaseApp         组合根 ApplicationContext（依赖 Infra/Services/Ai/Collaboration）
#   MyBaseUI          窗口、控制器、控件、展示模型（依赖 App/Services/Markdown/...）
# 每个目标编译自身源码时可使用全部分层目录（保持历史平铺 include），
# 但只对自己公开其源码所在目录，其余 include 路径一律 PRIVATE。
# ---------------------------------------------------------------------------
set(MYBASE_ALL_INCLUDE_DIRS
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

function(mybase_library NAME)
    cmake_parse_arguments(ARG "" "" "PUBLIC_INCLUDE_DIRS;SOURCES;LIBS" ${ARGN})
    add_library(${NAME} STATIC ${ARG_SOURCES})
    target_include_directories(${NAME} PUBLIC ${ARG_PUBLIC_INCLUDE_DIRS})
    target_include_directories(${NAME} PRIVATE ${MYBASE_ALL_INCLUDE_DIRS})
    target_link_libraries(${NAME} PUBLIC ${ARG_LIBS})
endfunction()

# ---- MyBaseCore: entities, shared value types, repository interfaces, settings ----
mybase_library(MyBaseCore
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
        src/core/tag.cpp
        src/core/tag.h
        src/core/repositories.h
        src/core/searchresult.h
        src/core/entities/noteentry.h
        src/core/entities/notetemplate.h
        src/core/entities/bookmark.h
        src/core/entities/revision.h
        src/core/repositories/templaterepository.h
        src/core/repositories/bookmarkrepository.h
        src/core/repositories/revisionrepository.h
    LIBS Qt6::Core
)

# ---- MyBaseMarkdown: markdown parsing and rendering ----
mybase_library(MyBaseMarkdown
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
    LIBS Qt6::Core Qt6::Gui
)

# ---- MyBaseSecurity: crypto, KDF, vault, draft protection ----
mybase_library(MyBaseSecurity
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
    LIBS Qt6::Core
)
if(WIN32)
    target_link_libraries(MyBaseSecurity PUBLIC bcrypt advapi32 crypt32)
else()
    target_link_libraries(MyBaseSecurity PUBLIC OpenSSL::Crypto)
endif()

# ---- MyBaseInfra: SQLite repository implementations ----
mybase_library(MyBaseInfra
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/infra/database"
        "${CMAKE_SOURCE_DIR}/src/infra/repositories"
    SOURCES
        src/infra/database/databasemanager.cpp
        src/infra/database/databasemanager.h
        src/infra/database/databaseschema.cpp
        src/infra/database/databaseschema.h
        src/infra/database/databasesqlhelpers.h
        src/infra/database/databaseerrorhandler.cpp
        src/infra/database/databaseerrorhandler.h
        src/infra/repositories/sqliterepositories.h
        src/infra/repositories/sqlitenoterepository.cpp
        src/infra/repositories/sqlitetagrepository.cpp
        src/infra/repositories/sqlitenotetagrepository.cpp
        src/infra/repositories/sqlitesearchrepository.cpp
        src/infra/repositories/sqlitetemplaterepository.cpp
        src/infra/repositories/sqlitetemplaterepository.h
        src/infra/repositories/sqlitebookmarkrepository.cpp
        src/infra/repositories/sqlitebookmarkrepository.h
        src/infra/repositories/sqliterevisionrepository.cpp
        src/infra/repositories/sqliterevisionrepository.h
    LIBS MyBaseCore Qt6::Sql
)

# ---- MyBaseServices: business services ----
mybase_library(MyBaseServices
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
        src/services/autosaveservice.cpp
        src/services/autosaveservice.h
        src/services/sessionservice.cpp
        src/services/sessionservice.h
        src/services/contentdelivery.cpp
        src/services/contentdelivery.h
    LIBS MyBaseCore MyBaseMarkdown MyBaseSecurity
        Qt6::Core Qt6::Concurrent Qt6::PrintSupport
)

# ---- MyBaseAi: AI writing service ----
mybase_library(MyBaseAi
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/ai"
    SOURCES
        src/ai/aiwritingservice.cpp
        src/ai/aiwritingservice.h
    LIBS MyBaseSecurity Qt6::Core Qt6::Network
)

# ---- MyBaseCollaboration: shared document implementation + collaboration client ----
mybase_library(MyBaseCollaboration
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/collaboration"
    SOURCES
        src/collaboration/automerge_document.cpp
        src/collaboration/automerge_document.h
        src/collaboration/collaboration_client.cpp
        src/collaboration/collaboration_client.h
    LIBS automerge Qt6::Core Qt6::Network Qt6::WebSockets
)

# ---- MyBaseApp: composition root (ApplicationContext) ----
mybase_library(MyBaseApp
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/app"
    SOURCES
        src/app/applicationcontext.cpp
        src/app/applicationcontext.h
    LIBS MyBaseCore MyBaseInfra MyBaseServices MyBaseAi MyBaseCollaboration
)

# ---- MyBaseUI: windows, controllers, widgets, presentation models ----
mybase_library(MyBaseUI
    PUBLIC_INCLUDE_DIRS
        "${CMAKE_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/src/ui"
        "${CMAKE_SOURCE_DIR}/src/ui/controllers"
        "${CMAKE_SOURCE_DIR}/src/ui/models"
        "${CMAKE_SOURCE_DIR}/src/ui/widgets"
        "${CMAKE_SOURCE_DIR}/src/ui/dialogs"
        "${CMAKE_SOURCE_DIR}/src/ui/styles"
    SOURCES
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
        src/ui/widgets/noteeditor.cpp
        src/ui/widgets/noteeditor.h
        src/ui/widgets/notetabmanager.cpp
        src/ui/widgets/notetabmanager.h
        src/ui/widgets/tagtreeview.cpp
        src/ui/widgets/tagtreeview.h
        src/ui/dialogs/tagselectiondialog.cpp
        src/ui/dialogs/tagselectiondialog.h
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
        src/ui/models/searchresultmodel.cpp
        src/ui/models/searchresultmodel.h
        src/ui/models/tagtreemodel.cpp
        src/ui/models/tagtreemodel.h
        src/ui/models/markdownoutlinemodel.cpp
        src/ui/models/markdownoutlinemodel.h
    LIBS MyBaseApp MyBaseServices MyBaseMarkdown MyBaseSecurity MyBaseCollaboration MyBaseAi
        Qt6::Widgets Qt6::WebEngineWidgets Qt6::PrintSupport Qt6::Concurrent
)

# ---- MyBaseCollaborationServer: standalone server (own entry + server logic) ----
add_executable(MyBaseCollaborationServer
    src/collaboration/server_main.cpp
    src/collaboration/collaboration_server.cpp
    src/collaboration/collaboration_server.h
)
target_include_directories(MyBaseCollaborationServer PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/collaboration"
)
target_link_libraries(MyBaseCollaborationServer PRIVATE MyBaseCollaboration Qt6::Core Qt6::Sql Qt6::Network Qt6::WebSockets)
if(WIN32)
    target_link_libraries(MyBaseCollaborationServer PRIVATE bcrypt advapi32)
endif()

# ---- MyBase: Qt desktop application (assembly of UI + services + infra) ----
add_executable(MyBase
    src/app/main.cpp
)
target_compile_definitions(MyBase PRIVATE MYBASE_VERSION="${PROJECT_VERSION}")
target_link_libraries(MyBase PRIVATE MyBaseUI MyBaseApp
    Qt6::Widgets Qt6::WebEngineWidgets
)
if(MSVC)
    target_compile_options(MyBase PRIVATE $<$<NOT:$<CONFIG:Debug>>:/O1> /GS- /sdl-)
endif()

if(MYBASE_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)

    add_executable(MyBaseCoreTests
        tests/test_core.cpp
    )
    target_include_directories(MyBaseCoreTests PRIVATE ${MYBASE_ALL_INCLUDE_DIRS})
    target_link_libraries(MyBaseCoreTests PRIVATE MyBaseApp MyBaseUI MyBaseMarkdown MyBaseSecurity Qt6::Test)
    add_test(NAME MyBaseCoreTests COMMAND MyBaseCoreTests)
endif()
