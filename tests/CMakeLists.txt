find_package(Qt${LEMON_QT_MAJOR_VERSION} ${LEMON_QT_MIN_VERSION} COMPONENTS Test REQUIRED)

add_subdirectory(integrated-test)
add_subdirectory(judging-controller)
add_subdirectory(cpu-topology)

# Judging regression targets: pure logic, parallel equivalence, case-level
# parallelism and stop latency.
add_subdirectory(judging-unit)
add_subdirectory(judging-parallel)
add_subdirectory(judging-cases)
add_subdirectory(judging-stop)
add_subdirectory(judging-soak)

# Throughput benchmark, skipped unless LEMON_JUDGE_BENCH=1 (not a gate).
add_subdirectory(judging-benchmark)

# Which directory the contest dialogs start in.  Registered as two ctest slots, one
# per layout, because portable mode is decided once per process.
add_subdirectory(portable-layout)

if (ENABLE_ONLINE_SERVER)
    add_subdirectory(server-smoke)
endif()

add_subdirectory(export-util)
add_subdirectory(cli-smoke)
add_subdirectory(translations)

if(WIN32)
    add_subdirectory(windows-sandbox)
    add_subdirectory(sleep-inhibitor)
endif()
