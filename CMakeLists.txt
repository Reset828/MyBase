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

# Layer include paths keep historical flat includes (#include "note.h")
# working while source files live in layer directories.
set(MYBASE_INCLUDE_DIRS
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/app"
    "${CMAKE_SOURCE_DIR}/src/core"
    "${CMAKE_SOURCE_DIR}/src/markdown"
    "${CMAKE_SOURCE_DIR}/src/infra"
    "${CMAKE_SOURCE_DIR}/src/security"
    "${CMAKE_SOURCE_DIR}/src/services"
    "${CMAKE_SOURCE_DIR}/src/ai"
    "${CMAKE_SOURCE_DIR}/src/ui"
)

# ---- MyBaseCore: non-UI library (domain, markdown, storage, security, services) ----
set(MYBASE_CORE_SOURCES
    src/app/applicationcontext.cpp
    src/app/appsettings.cpp
    src/core/note.cpp
    src/core/tag.cpp
    src/core/notelistmodel.cpp
    src/core/searchresultmodel.cpp
    src/core/tagtreemodel.cpp
    src/markdown/markdownparser.cpp
    src/markdown/markdownhtmlrenderer.cpp
    src/markdown/markdownhighlighter.cpp
    src/markdown/markdownoutlinemodel.cpp
    src/infra/databasemanager.cpp
    src/infra/databaseschema.cpp
    src/infra/databaseerrorhandler.cpp
    src/infra/sqlitenoterepository.cpp
    src/infra/sqlitetagrepository.cpp
    src/infra/sqlitenotetagrepository.cpp
    src/infra/sqlitesearchrepository.cpp
    src/security/aescrypto.cpp
    src/security/passwordkdf.cpp
    src/security/vaultmanager.cpp
    src/security/vaultcredentialstore.cpp
    src/security/aicredentials.cpp
    src/security/sessionstate.cpp
    src/services/notemanager.cpp
    src/services/tagmanager.cpp
    src/services/searchengine.cpp
    src/services/localfeatures.cpp
    src/services/contentdelivery.cpp
    src/ai/aiwritingservice.cpp
    src/collaboration/automerge_document.cpp
    src/collaboration/collaboration_client.cpp
)

set(MYBASE_CORE_HEADERS
    src/app/applicationcontext.h
    src/app/appsettings.h
    src/core/note.h
    src/core/tag.h
    src/core/repositories.h
    src/core/searchresult.h
    src/core/notelistmodel.h
    src/core/searchresultmodel.h
    src/core/tagtreemodel.h
    src/markdown/markdownparser.h
    src/markdown/markdownhtmlrenderer.h
    src/markdown/markdownhighlighter.h
    src/markdown/markdownblock.h
    src/markdown/markdownoutlinemodel.h
    src/infra/databasemanager.h
    src/infra/databaseschema.h
    src/infra/databasesqlhelpers.h
    src/infra/databaseerrorhandler.h
    src/infra/sqliterepositories.h
    src/security/aescrypto.h
    src/security/passwordkdf.h
    src/security/vaultmanager.h
    src/security/vaultcredentialstore.h
    src/security/aicredentials.h
    src/security/sessionstate.h
    src/services/notemanager.h
    src/services/tagmanager.h
    src/services/searchengine.h
    src/services/localfeatures.h
    src/services/contentdelivery.h
    src/ai/aiwritingservice.h
    src/collaboration/automerge_document.h
    src/collaboration/collaboration_client.h
)

add_library(MyBaseCore STATIC ${MYBASE_CORE_SOURCES} ${MYBASE_CORE_HEADERS})
target_include_directories(MyBaseCore PUBLIC ${MYBASE_INCLUDE_DIRS})
target_link_libraries(MyBaseCore PUBLIC
    Qt6::Core Qt6::Sql Qt6::Concurrent Qt6::Gui Qt6::Network Qt6::WebSockets Qt6::PrintSupport automerge
)

# ---- MyBaseCollaborationServer: standalone collaboration server ----
add_executable(MyBaseCollaborationServer
    src/collaboration/server_main.cpp
    src/collaboration/collaboration_server.cpp
    src/collaboration/collaboration_server.h
    src/collaboration/automerge_document.cpp
    src/collaboration/automerge_document.h
)
target_include_directories(MyBaseCollaborationServer PRIVATE ${MYBASE_INCLUDE_DIRS})
target_link_libraries(MyBaseCollaborationServer PRIVATE Qt6::Core Qt6::Sql Qt6::Network Qt6::WebSockets automerge)
if(WIN32)
    target_link_libraries(MyBaseCollaborationServer PRIVATE bcrypt advapi32)
endif()

# ---- MyBase: Qt desktop application (UI + composition root) ----
set(MYBASE_UI_SOURCES
    src/app/main.cpp
    src/ui/mainwindow.cpp
    src/ui/aimenucontroller.cpp
    src/ui/noteeditor.cpp
    src/ui/notetabmanager.cpp
    src/ui/tagtreeview.cpp
    src/ui/tagselectiondialog.cpp
    src/ui/trashdialog.cpp
    src/ui/passworddialog.cpp
    src/ui/encryptednotesdialog.cpp
    src/ui/encryptednoteviewdialog.cpp
)

set(MYBASE_UI_HEADERS
    src/ui/mainwindow.h
    src/ui/aimenucontroller.h
    src/ui/noteeditor.h
    src/ui/notetabmanager.h
    src/ui/tagtreeview.h
    src/ui/tagselectiondialog.h
    src/ui/trashdialog.h
    src/ui/passworddialog.h
    src/ui/encryptednotesdialog.h
    src/ui/encryptednoteviewdialog.h
    src/ui/themestylesheet.h
)

add_executable(MyBase ${MYBASE_UI_SOURCES} ${MYBASE_UI_HEADERS})
target_compile_definitions(MyBase PRIVATE MYBASE_VERSION="${PROJECT_VERSION}")
target_link_libraries(MyBase PRIVATE MyBaseCore
    Qt6::Widgets Qt6::WebEngineWidgets
)
if(MSVC)
    target_compile_options(MyBase PRIVATE $<$<NOT:$<CONFIG:Debug>>:/O1> /GS- /sdl-)
endif()

if(WIN32)
    target_link_libraries(MyBase PRIVATE bcrypt advapi32 crypt32)
    target_link_libraries(MyBaseCore INTERFACE bcrypt advapi32 crypt32)
endif()

if(NOT WIN32)
    target_link_libraries(MyBaseCore INTERFACE OpenSSL::Crypto)
endif()

if(MYBASE_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)

    add_executable(MyBaseCoreTests
        tests/test_core.cpp
    )
    target_include_directories(MyBaseCoreTests PRIVATE ${MYBASE_INCLUDE_DIRS})
    target_link_libraries(MyBaseCoreTests PRIVATE MyBaseCore Qt6::Test)
    add_test(NAME MyBaseCoreTests COMMAND MyBaseCoreTests)
endif()
