# ==================================================================================
# Test: translations
#
# Pins two behaviours of the UI language handling: Qt's own catalogues must never
# appear in the "interface language" picker, and they must be installed together
# with the application catalogue so Qt's standard widgets follow the language too.
# ==================================================================================

find_package(Qt${LEMON_QT_MAJOR_VERSION} ${LEMON_QT_MIN_VERSION} COMPONENTS Test REQUIRED)

add_executable(translations-test main.cpp)

target_precompile_headers(translations-test REUSE_FROM lemon-core)

# The test copies the application catalogue the build produced into <appdir>/lang,
# so it has to exist first.
add_dependencies(translations-test lemon)

target_include_directories(translations-test PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}
    ${spdlog_DIR}/include
)

target_link_libraries(translations-test PRIVATE
    lemon-base
    SingleApplication::SingleApplication
    ${LEMON_QT_LIBNAME}::Test
    ${LEMON_QT_LIBS}
    spdlog::spdlog
)

target_compile_definitions(translations-test PRIVATE
    TEST_PROJECT_QM_DIR="${CMAKE_BINARY_DIR}"
)

add_test(NAME translations COMMAND translations-test)
set_tests_properties(translations PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    TIMEOUT 60
)
