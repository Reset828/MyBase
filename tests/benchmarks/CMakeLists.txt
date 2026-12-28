find_package(Qt5 REQUIRED COMPONENTS Test)

foreach(probe IN ITEMS editor_probe list_probe)
    add_executable(${probe} ${probe}.cpp)
    target_include_directories(${probe} PRIVATE ${MAINTFLOW_ALL_INCLUDE_DIRS})
    target_link_libraries(${probe} PRIVATE MaintFlowUI Qt5::Test Qt5::QuickWidgets)
endforeach()
target_sources(list_probe PRIVATE ${MAINTFLOW_SQLITE_FIXTURE})

add_executable(collaboration_probe collaboration_probe.cpp
    ../../src/collaboration/collaboration_server.cpp
    ../../src/collaboration/collaboration_server.h)
target_link_libraries(collaboration_probe PRIVATE MaintFlowCollaboration Qt5::Sql)
if(WIN32)
    target_link_libraries(collaboration_probe PRIVATE bcrypt advapi32)
endif()
