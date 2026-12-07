cmake_minimum_required(VERSION 3.16)

project(HeatExchangerDesigner VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(HX_BUILD_GUI   "Собирать Qt-приложение"           ON)
option(HX_BUILD_TESTS "Собирать тесты и бенчмарк (без Qt)" ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

# ---------------------------------------------------------------- OpenMP
find_package(OpenMP REQUIRED)

# ---------------------------------------------------------------- Ядро расчёта (чистый C++ + OpenMP)
add_library(hxcore STATIC
    src/core/properties.h   src/core/properties.cpp
    src/core/thermal.h      src/core/thermal.cpp
    src/core/correlations.h src/core/correlations.cpp
    src/core/design.h       src/core/design.cpp
    src/core/optimizer.h    src/core/optimizer.cpp
)
target_include_directories(hxcore PUBLIC src/core)
target_link_libraries(hxcore PUBLIC OpenMP::OpenMP_CXX)

# ---------------------------------------------------------------- Тесты и бенчмарк
if(HX_BUILD_TESTS)
    enable_testing()
    add_executable(hx_tests tests/test_main.cpp tests/test_data.h tests/sample_case.h)
    target_include_directories(hx_tests PRIVATE tests)
    target_link_libraries(hx_tests PRIVATE hxcore)
    add_test(NAME core_tests COMMAND hx_tests)

    add_executable(hx_bench bench/bench_main.cpp)
    target_include_directories(hx_bench PRIVATE tests)
    target_link_libraries(hx_bench PRIVATE hxcore)
endif()

# ---------------------------------------------------------------- Qt Widgets приложение
if(HX_BUILD_GUI)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTOUIC ON)
    set(CMAKE_AUTORCC ON)

    # Подходит и Qt 6, и Qt 5.15
    find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Sql)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Sql)

    set(GUI_SOURCES
        src/gui/main.cpp
        src/gui/mainwindow.h        src/gui/mainwindow.cpp
        src/gui/database.h          src/gui/database.cpp
        src/gui/designworker.h      src/gui/designworker.cpp
        src/gui/paretoplot.h        src/gui/paretoplot.cpp
        src/gui/comparisondialog.h  src/gui/comparisondialog.cpp  src/gui/comparisondialog.ui
        src/gui/benchmarkdialog.h   src/gui/benchmarkdialog.cpp   src/gui/benchmarkdialog.ui
        src/gui/serialization.h     src/gui/serialization.cpp
        resources.qrc
    )

    if(QT_VERSION_MAJOR GREATER_EQUAL 6)
        qt_add_executable(HeatExchangerDesigner MANUAL_FINALIZATION ${GUI_SOURCES})
    else()
        add_executable(HeatExchangerDesigner ${GUI_SOURCES})
    endif()

    target_include_directories(HeatExchangerDesigner PRIVATE src/gui)
    target_link_libraries(HeatExchangerDesigner PRIVATE
        hxcore
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Sql
    )
    set_target_properties(HeatExchangerDesigner PROPERTIES
        WIN32_EXECUTABLE ON
        MACOSX_BUNDLE ON
    )
    if(QT_VERSION_MAJOR GREATER_EQUAL 6)
        qt_finalize_executable(HeatExchangerDesigner)
    endif()
endif()
