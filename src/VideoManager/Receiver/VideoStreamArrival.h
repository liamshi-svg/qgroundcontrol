#pragma once

#include <optional>

#include <QtCore/QtTypes>

/// Frames that kept coming: none more than MAX_GAP_MS after the one before. Times are MonotonicClock's.
struct VideoFrameRun
{
    static constexpr qint64 MAX_GAP_MS = 1500;

    friend bool operator==(const VideoFrameRun&, const VideoFrameRun&) = default;

    qint64 beganMs = 0;
    qint64 lastMs = 0;
};

/// The latest frames of a stream's current session; no value before the first one.
struct VideoStreamArrival
{
    friend bool operator==(const VideoStreamArrival&, const VideoStreamArrival&) = default;

    std::optional<VideoFrameRun> data{};
    /// Those that reached the current video output.
    std::optional<VideoFrameRun> pictures{};
};
