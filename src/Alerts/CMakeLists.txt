# ============================================================================
# Alerts Module
# Alert events: ids, times, and when an alert starts, ends or reopens
# ============================================================================

target_sources(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
        AlertEvent.cc
        AlertEvent.h
        AlertEventLog.cc
        AlertEventLog.h
        VideoAlertJudge.cc
        VideoAlertJudge.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
