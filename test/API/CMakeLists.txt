# ============================================================================
# API Unit Tests
# ============================================================================

target_sources(
    QGCUnitTests
    PRIVATE
        AccessControllerTest.cc
        AccessControllerTest.h
        AirspaceCoreTest.cc
        AirspaceCoreTest.h
        AirspaceUpdaterTest.cc
        AirspaceUpdaterTest.h
        DeviceBatteryTest.cc
        DeviceBatteryTest.h
)

target_include_directories(
    QGCUnitTests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/src/Toolbar
)
target_link_libraries(QGCUnitTests PRIVATE AirspaceCore)

add_qgc_test(AccessControllerTest LABELS Unit)
add_qgc_test(AirspaceCoreTest LABELS Unit)
add_qgc_test(AirspaceUpdaterTest LABELS Unit)
add_qgc_test(DeviceBatteryTest LABELS Unit)
