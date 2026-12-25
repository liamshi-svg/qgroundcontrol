#pragma once

#include <cstdint>

#include <QtCore/QMetaType>
#include <QtCore/QtTypes>

/// Why a VideoReceiver's stream shows no picture, as far as its backend can tell. The causes follow the way of a frame:
/// the source is reached, its data arrives, the data is decoded.
struct VideoStreamFailure
{
    enum class Cause : uint8_t
    {
        None,  ///< No failure, or one the backend can't tell the cause of.

        // The source isn't reached.
        ConnectFailed,    ///< Failed before the first data, for none of the reasons below.
        HostUnreachable,  ///< No connection to the server.
        Unauthorized,     ///< The server refused the credentials, or wants some.
        NotFound,         ///< The server has no such stream.
        PortUnavailable,  ///< The local UDP port can't be listened on, as when another program has it.

        // The source is reached, but its data doesn't arrive.
        NoData,       ///< None since the stream was started.
        DataStopped,  ///< There was some since the stream was started.
        StreamEnded,  ///< The source ended the stream, and a listening one has got no data since.

        // Data arrives, but no picture comes of it.
        UnrecognizedData,  ///< RTP packets that yield no video, as when they carry another codec than the URI names.
        NoDecoder,         ///< No decoder is installed for the stream.
        DecoderStalled,    ///< The decoder gives no picture and no error, as also when many packets are lost.
        DecodeFailed,      ///< Any other failure to decode.
    };

    /// Told of a stream whose data arrives and is recognized: the arrival of data doesn't settle it, a picture does.
    constexpr bool decoding() const
    {
        return (cause == Cause::NoDecoder) || (cause == Cause::DecoderStalled) || (cause == Cause::DecodeFailed);
    }

    friend bool operator==(const VideoStreamFailure&, const VideoStreamFailure&) = default;

    Cause cause = Cause::None;
    /// The status of the RTSP response the failure is about; 0 without one.
    int rtspStatus = 0;
    /// NoData, DataStopped, DecoderStalled, when the watchdog told: since when no data, or no picture, has come, on
    /// MonotonicClock. A time rather than a duration, which would be off by as long as the report takes to arrive. 0
    /// when something else told. UnrecognizedData after a stream had data: since when packets have kept coming.
    qint64 silentSinceMs = 0;
};

Q_DECLARE_METATYPE(VideoStreamFailure)
