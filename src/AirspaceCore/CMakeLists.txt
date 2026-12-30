qt_add_library(
    AirspaceCore STATIC
    AirspaceCatalog.cc
    AirspaceCatalog.h
    AirspaceDataset.cc
    AirspaceDataset.h
    AirspaceFetcher.cc
    AirspaceFetcher.h
)

target_include_directories(AirspaceCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(
    AirspaceCore
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        Qt6::Positioning
    PRIVATE Qt6::Concurrent
)
