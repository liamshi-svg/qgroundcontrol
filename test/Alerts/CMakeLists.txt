# ============================================================================
# Alerts Unit Tests
# ============================================================================

target_sources(
    QGCUnitTests
    PRIVATE
        AlertEventLogTest.cc
        AlertEventLogTest.h
)

target_include_directories(QGCUnitTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_qgc_test(AlertEventLogTest LABELS Unit)
