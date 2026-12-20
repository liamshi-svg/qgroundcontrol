if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    # Built on its own: cmake -S tools/AirspaceUpdater -B build-updater
    cmake_minimum_required(VERSION 3.25)
    project(
        TTGCSAirspaceUpdater
        VERSION 1.1.3
        LANGUAGES CXX
    )
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    find_package(
        Qt6 REQUIRED
        COMPONENTS
            Core
            Gui
            Widgets
            Network
            Concurrent
            Positioning
            LinguistTools
    )
    add_subdirectory(../../src/AirspaceCore AirspaceCore)
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets Network LinguistTools)
endif()

set(AIRSPACE_UPDATER_VERSION
    "1.1.3"
    CACHE STRING "Version shown by the airspace updater"
)

qt_add_executable(
    TTGCSAirspaceUpdater
    WIN32
    AirspaceFetcher.cc
    AirspaceFetcher.h
    UpdaterWindow.cc
    UpdaterWindow.h
    main.cc
)

if(COMMAND qgc_configure_target)
    qgc_configure_target(TTGCSAirspaceUpdater)
endif()

target_compile_definitions(TTGCSAirspaceUpdater PRIVATE AIRSPACE_UPDATER_VERSION="${AIRSPACE_UPDATER_VERSION}")

target_link_libraries(
    TTGCSAirspaceUpdater
    PRIVATE
        AirspaceCore
        Qt6::Widgets
        Qt6::Network
        Qt6::Concurrent
)

qt_add_translations(
    TTGCSAirspaceUpdater
    TS_FILES translations/airspace_updater_zh_TW.ts
    RESOURCE_PREFIX /i18n
)
