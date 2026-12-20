#pragma once

#include <memory>
#include <optional>

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QString>

#include "AirspaceDataset.h"

class QNetworkAccessManager;

/// Talks to the public GIS of the Civil Aeronautics Administration.
class AirspaceFetcher : public QObject
{
    Q_OBJECT

public:
    enum class Code
    {
        Ok,
        NetworkError,
        BadAnswer,
        NoData,
        Changed,
        NoUsableZones,
        StageFailed
    };
    Q_ENUM(Code)

    struct Outcome
    {
        Code code = Code::Ok;
        QString detail;
        AirspaceCore::StageResult stage;
        AirspaceCore::Fingerprint fingerprint;
        QString retrievedAt;
        int redCount = 0;
        int yellowCount = 0;
        int dropped = 0;
    };

    explicit AirspaceFetcher(QObject* parent = nullptr);

    bool busy() const { return _busy; }

    /// Asks the server for the fingerprint of both layers.
    void checkRemote();

    /// Downloads both layers and writes the three data files into @a stagingDirectory. The folder belongs to the
    /// updater: it is emptied first, and removed again when the data does not load.
    void download(const QString& stagingDirectory);

signals:
    void remoteChecked(AirspaceFetcher::Code code, const QString& detail, const AirspaceCore::Fingerprint& fingerprint);
    void progress(int percent);
    void downloadFinished(const AirspaceFetcher::Outcome& outcome);

private:
    struct Job;
    using FingerprintHandler = std::function<void(Code, const QString&, const AirspaceCore::Fingerprint&)>;

    void _fingerprint(const FingerprintHandler& handler);
    void _requestIds(const std::shared_ptr<Job>& job, int layerIndex);
    void _requestPages(const std::shared_ptr<Job>& job, int layerIndex, qsizetype offset);
    void _finishDownload(const std::shared_ptr<Job>& job);
    void _fail(const std::shared_ptr<Job>& job, Code code, const QString& detail);

    QNetworkAccessManager* _network = nullptr;
    bool _busy = false;
};

Q_DECLARE_METATYPE(AirspaceCore::Fingerprint)
Q_DECLARE_METATYPE(AirspaceFetcher::Outcome)
