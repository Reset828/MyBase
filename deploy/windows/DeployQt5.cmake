cmake_minimum_required(VERSION 3.25)

# Both executables normally share a directory and may link in parallel.
get_filename_component(output_dir "${APP}" DIRECTORY)
file(LOCK "${output_dir}/.mybase-qt-deploy.lock" GUARD PROCESS TIMEOUT 120)

# windeployqt also invokes qmake and qmlimportscanner. Keep them on the same kit.
get_filename_component(qt_root "${QT_BIN}" DIRECTORY)
set(ENV{QTDIR} "${qt_root}")
set(ENV{PATH} "${QT_BIN};$ENV{PATH}")
set(mode --release)
set(suffix "")
if(QT_DEBUG)
    set(mode --debug)
    set(suffix d)
endif()
if(QML_DIR)
    list(APPEND mode --qmldir "${QML_DIR}")
endif()
execute_process(
    COMMAND "${QT_BIN}/windeployqt.exe" ${mode} --no-compiler-runtime --verbose 0 "${APP}"
    COMMAND_ERROR_IS_FATAL ANY)

# Some Qt 5 kits link zstd and OpenSSL directly and ship additional plugins
# whose dependencies windeployqt does not collect. Inspect the actual imports.
set(search_dirs "${QT_BIN}")
if(OPENSSL_BIN)
    list(APPEND search_dirs "${OPENSSL_BIN}")
else()
    # The x64 MySQL Connector/ODBC MSI installs a matching pair of OpenSSL DLLs.
    set(odbc_key "HKLM/SOFTWARE/ODBC/ODBCINST.INI")
    cmake_host_system_information(RESULT drivers QUERY WINDOWS_REGISTRY "${odbc_key}" SUBKEYS VIEW 64)
    list(FILTER drivers INCLUDE REGEX "^MySQL ODBC [0-9.]+ Unicode Driver$")
    list(SORT drivers COMPARE NATURAL ORDER DESCENDING)
    foreach(driver IN LISTS drivers)
        cmake_host_system_information(RESULT dll QUERY WINDOWS_REGISTRY "${odbc_key}/${driver}" VALUE Driver VIEW 64)
        get_filename_component(driver_dir "${dll}" DIRECTORY)
        list(APPEND search_dirs "${driver_dir}")
    endforeach()
endif()

if(EXISTS "${TOOL_DIR}/dumpbin.exe")
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL dumpbin)
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${TOOL_DIR}/dumpbin.exe")
endif()
file(GLOB plugins
    "${output_dir}/imageformats/qpdf${suffix}.dll"
    "${output_dir}/platforminputcontexts/qtvirtualkeyboardplugin${suffix}.dll")
file(GET_RUNTIME_DEPENDENCIES
    LIBRARIES "${QT_BIN}/Qt5Core${suffix}.dll" "${QT_BIN}/Qt5Network${suffix}.dll" ${plugins}
    DIRECTORIES ${search_dirs}
    PRE_INCLUDE_REGEXES "^((libssl|libcrypto)[^/]*|zstd|qt5pdfd?|qt5virtualkeyboardd?)[.]dll$"
    PRE_EXCLUDE_REGEXES ".*"
    RESOLVED_DEPENDENCIES_VAR extra
    UNRESOLVED_DEPENDENCIES_VAR missing)
if(missing)
    message(FATAL_ERROR "Missing Qt dependencies: ${missing}. Check the Qt kit and MYBASE_OPENSSL_BIN.")
endif()
foreach(dll IN LISTS extra)
    get_filename_component(name "${dll}" NAME)
    file(COPY_FILE "${dll}" "${output_dir}/${name}" ONLY_IF_DIFFERENT)
endforeach()
