#pragma once

#include <functional>
#include <memory>

#include <QtCore/QObject>
#include <QtCore/QString>

#include "AirspaceDataset.h"

class QNetworkAccessManager;

/// Downloads the red and yellow zones from the public GIS of the Civil Aeronautics Administration.
class AirspaceFetcher : public QObject
{
    Q_OBJECT

public:
    enum class Code
    {
        Ok,
        NetworkError,
        BadAnswer,
        Changed,  ///< The layers changed while they were being read
        NoUsableZones,
        StageFailed,
        Cancelled
    };
    Q_ENUM(Code)

    struct Outcome
    {
        Code code = Code::Ok;
        QString detail = {};
        QString retrievedAt = {};
        int redCount = 0;
        int yellowCount = 0;
    };

    explicit AirspaceFetcher(QObject* parent = nullptr);

    bool busy() const { return _busy; }

    void setServiceUrl(const QString& url) { _serviceUrl = url; }

    /// Asks the server for the fingerprint of both layers.
    void checkRemote();

    /// Downloads both layers and writes the data files into @a stagingDirectory, which is emptied first.
    void download(const QString& stagingDirectory);

    /// Ends a check or download before its next request. It still reports back, with Code::Cancelled.
    void cancel() { _cancelled = _busy; }

signals:
    void remoteChecked(AirspaceFetcher::Code code, const QString& detail, const AirspaceCore::Fingerprint& fingerprint);
    void progress(int percent);
    void downloadFinished(const AirspaceFetcher::Outcome& outcome);

private:
    struct Job;
    struct Answer;
    using AnswerHandler = std::function<void(const Answer&)>;
    using FingerprintHandler = std::function<void(Code, const QString&, const AirspaceCore::Fingerprint&)>;

    void _query(int layer, const QList<QPair<QString, QString>>& items, const AnswerHandler& handler);
    void _fingerprint(const FingerprintHandler& handler);
    void _requestIds(const std::shared_ptr<Job>& job, int layerIndex);
    void _requestPages(const std::shared_ptr<Job>& job, int layerIndex, qsizetype offset);
    void _finishDownload(const std::shared_ptr<Job>& job);
    void _finish(const Outcome& outcome);

    QNetworkAccessManager* _network = nullptr;
    QString _serviceUrl;
    bool _busy = false;
    bool _cancelled = false;
};
