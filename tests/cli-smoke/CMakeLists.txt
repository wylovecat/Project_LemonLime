# ==================================================================================
# Test: lemon-cli
#
# Drives the real lemon-cli binary the way a user does - process in, exit code and
# output out - so the command line contracts (contest discovery, the scoreboard
# formats, the selection filters, the exit codes) stay pinned.
#
# The CLI sources are linked in as well, for the parts that are easier to test as
# a library (contest loading, result rendering).  Only the executable is started
# from the tests, never linked, so main() cannot collide.
# ==================================================================================

if(NOT ENABLE_CLI)
    message(STATUS "cli-smoke skipped: ENABLE_CLI=OFF")
    return()
endif()

find_package(Qt${LEMON_QT_MAJOR_VERSION} ${LEMON_QT_MIN_VERSION} COMPONENTS Test REQUIRED)

add_executable(cli-smoke main.cpp)

target_precompile_headers(cli-smoke REUSE_FROM lemon-core)

if(NOT WIN32)
    add_dependencies(cli-smoke watcher_unix)
endif()

# The real binary under test, built before the test runs.
add_dependencies(cli-smoke lemon-cli)

target_include_directories(cli-smoke PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/tests
    ${CMAKE_BINARY_DIR}
    ${spdlog_DIR}/include
)

target_link_libraries(cli-smoke PRIVATE
    lemon-cli-lib
    lemon-core
    lemon-base
    SingleApplication::SingleApplication
    ${LEMON_QT_LIBNAME}::Test
    ${LEMON_QT_LIBS}
    spdlog::spdlog
)

target_compile_definitions(cli-smoke PRIVATE
    TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data/TestContest1"
    LEMON_CLI_EXECUTABLE="$<TARGET_FILE:lemon-cli>"
)

if(ENABLE_ONLINE_SERVER)
    target_compile_definitions(cli-smoke PRIVATE LEMON_ONLINE_SERVER)
endif()

add_test(NAME cli-smoke COMMAND cli-smoke)
set_tests_properties(cli-smoke PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    TIMEOUT 600
)
