# QAL - Quant Abstract Layer
# A dependency-free C++ backtest kernel.
cmake_minimum_required(VERSION 3.15)
project(qal VERSION 0.1.1 LANGUAGES CXX)

# C++98 only: no modern syntax.
set(CMAKE_CXX_STANDARD 98)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    # /utf-8: sources are UTF-8; MSVC would otherwise mis-parse multi-byte text.
    add_compile_options(/utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include_directories(include)

set(QAL_HEADERS
    include/qal/types.h
    include/qal/strategy.h
    include/qal/position.h
    include/qal/exec.h
    include/qal/metrics.h
    include/qal/data.h
    include/qal/ta.h
    include/qal/ta_stream.h
    include/qal/engine.h
    include/qal/portfolio.h
    include/qal/qal.h
)

set(QAL_SOURCES
    src/engine.cpp
    src/position.cpp
    src/exec.cpp
    src/metrics.cpp
    src/data.cpp
    src/ta.cpp
    src/ta_supertrend.cpp
    src/ta_stream.cpp
    src/strategy.cpp
    src/portfolio.cpp
)

add_library(qal STATIC ${QAL_SOURCES} ${QAL_HEADERS})
target_include_directories(qal PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

include(GNUInstallDirs)
install(TARGETS qal ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/qal DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE README.md DESTINATION .)
set(CPACK_PACKAGE_NAME "qal")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "QAL backtest framework")
set(CPACK_GENERATOR "ZIP")
include(CPack)
source_group("Header Files" FILES ${QAL_HEADERS})
source_group("Source Files" FILES ${QAL_SOURCES})

# Tests (no external framework needed)
enable_testing()
add_executable(qal_tests tests/test_qal.cpp)
target_link_libraries(qal_tests PRIVATE qal)
target_compile_definitions(qal_tests PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
add_test(NAME qal_tests COMMAND qal_tests)

# Optional throughput benchmark
option(QAL_BUILD_BENCH "Build the qal_bench throughput benchmark" ON)
if(QAL_BUILD_BENCH)
    add_executable(qal_bench bench/bench.cpp)
    target_link_libraries(qal_bench PRIVATE qal)
endif()

# Sample strategies (generic textbook rules, no proprietary logic)
option(QAL_BUILD_SAMPLES "Build the sample strategies" ON)
if(QAL_BUILD_SAMPLES)
    set(SAMPLE_SOURCES
        samples/ma_cross/main.cpp
        samples/breakout/main.cpp
        samples/rsi_reversal/main.cpp
        samples/supertrend/main.cpp
        samples/cross_section/main.cpp
        samples/sample_common.h
    )
    add_executable(qal_sample_ma samples/ma_cross/main.cpp)
    target_link_libraries(qal_sample_ma PRIVATE qal)

    add_executable(qal_sample_breakout samples/breakout/main.cpp)
    target_link_libraries(qal_sample_breakout PRIVATE qal)

    add_executable(qal_sample_rsi samples/rsi_reversal/main.cpp)
    target_link_libraries(qal_sample_rsi PRIVATE qal)

    add_executable(qal_sample_supertrend samples/supertrend/main.cpp)
    target_link_libraries(qal_sample_supertrend PRIVATE qal)

    add_executable(qal_sample_cross_section samples/cross_section/main.cpp)
    target_link_libraries(qal_sample_cross_section PRIVATE qal)

    source_group("Samples" FILES ${SAMPLE_SOURCES})
endif()
