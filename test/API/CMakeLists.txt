# ============================================================================
# API Unit Tests
# ============================================================================

target_sources(
    QGCUnitTests
    PRIVATE
        AccessControllerTest.cc
        AccessControllerTest.h
)

target_include_directories(QGCUnitTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_qgc_test(AccessControllerTest LABELS Unit)
