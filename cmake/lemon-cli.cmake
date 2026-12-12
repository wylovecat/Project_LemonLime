# ==================================================================================
# Lemon CLI
#
# A console front end for judging, listing, exporting and serving a contest
# without the desktop UI: NOI Linux, judge machines, CI, a systemd unit.
#
#   lemon-cli judge contest.cdf --contestant user1 --format json
#
# The sources live in src/cli.  They are built into a static library so the
# cli-smoke test can link the same code without colliding with main().
# ==================================================================================

option(ENABLE_CLI "Build the lemon-cli console tool" ON)
LEMONLOG(ENABLE_CLI)

if(NOT ENABLE_CLI)
    message(STATUS "lemon-cli disabled (ENABLE_CLI=OFF)")
    return()
endif()

set(LEMON_BASEDIR_CLI ${CMAKE_SOURCE_DIR}/src/cli)

set(LEMON_CLI_SOURCES
    ${LEMON_BASEDIR_CLI}/cliapplication.cpp
    ${LEMON_BASEDIR_CLI}/clicontest.cpp
    ${LEMON_BASEDIR_CLI}/cliexport.cpp
    ${LEMON_BASEDIR_CLI}/clijudge.cpp
    ${LEMON_BASEDIR_CLI}/clioutput.cpp
    ${LEMON_BASEDIR_CLI}/cliserver.cpp
    )

add_library(lemon-cli-lib STATIC ${LEMON_CLI_SOURCES})

target_precompile_headers(lemon-cli-lib REUSE_FROM lemon-core)

target_include_directories(lemon-cli-lib PUBLIC
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}
    ${spdlog_DIR}/include
    )

target_link_libraries(lemon-cli-lib PUBLIC
    lemon-core
    lemon-base
    ${LEMON_QT_LIBS}
    spdlog::spdlog
    )

# The scoreboard exports reuse ExportUtil's widget-free writers.  On Windows the
# XLS export is the only part of it that needs AxContainer, and the CLI does not
# build that path, so the plain source file is enough here.
target_sources(lemon-cli-lib PRIVATE
    ${CMAKE_SOURCE_DIR}/src/component/exportutil/exportutil.cpp
    ${CMAKE_SOURCE_DIR}/src/component/exportutil/exportutil.h
    )

if(ENABLE_ONLINE_SERVER)
    # The service itself, without its desktop configuration dialog.
    target_sources(lemon-cli-lib PRIVATE ${LEMON_SERVER_CORE_SOURCES})
    target_compile_definitions(lemon-cli-lib PRIVATE LEMON_ONLINE_SERVER)
    target_include_directories(lemon-cli-lib PRIVATE ${CMAKE_SOURCE_DIR}/src/server)
endif()

# The logging helper (LOG/DEBUG) is part of lemon-base, which already carries the
# spdlog include path; the CLI adds nothing of its own here.

add_executable(lemon-cli ${LEMON_BASEDIR_CLI}/main.cpp)
target_link_libraries(lemon-cli PRIVATE lemon-cli-lib)

if(NOT WIN32)
    # Judging on Unix copies the watcher out of the :/watcher resource, exactly as
    # the desktop binary does.
    add_dependencies(lemon-cli watcher_unix)
    target_sources(lemon-cli PRIVATE ${CMAKE_BINARY_DIR}/watcher.qrc)
endif()

if(ENABLE_ONLINE_SERVER)
    # The online service hands its web pages out of the resource system, so the
    # resource file belongs to the executable (a static library only contributes
    # an object that something else already references).
    target_sources(lemon-cli PRIVATE ${LEMON_SERVER_RESOURCES})
    target_link_libraries(lemon-cli PRIVATE ${LEMON_QT_LIBNAME}::HttpServer)
endif()

if(WIN32)
    # A console subsystem, so the tool writes to the terminal it was started from.
    set_target_properties(lemon-cli PROPERTIES SUFFIX ".exe")
endif()

if(ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT LEMON_CLI_LTO_SUPPORTED OUTPUT _lemon_cli_lto_error)

    if(LEMON_CLI_LTO_SUPPORTED)
        set_property(TARGET lemon-cli-lib lemon-cli PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endif()
