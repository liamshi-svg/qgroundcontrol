#pragma once

#include <QtCore/QDeadlineTimer>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtQmlIntegration/QtQmlIntegration>

#include "AirspaceFetcher.h"

/// Keeps the airspace data up to date: compares it with the public GIS at start and then daily, and replaces it when
/// the server has something else. The data in use stays when anything fails.
class AirspaceUpdater : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    friend class AirspaceUpdaterTest;

    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY automaticChanged)
    /// Set in flight: nothing is downloaded, and a running download is given up
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    /// The folder of the data in use, which the server is compared with
    Q_PROPERTY(QString currentFolder READ currentFolder WRITE setCurrentFolder NOTIFY currentFolderChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit AirspaceUpdater(QObject* parent = nullptr);

    bool automatic() const { return _automatic; }

    void setAutomatic(bool automatic);

    bool paused() const { return _paused; }

    void setPaused(bool paused);

    QString currentFolder() const { return _currentFolder; }

    void setCurrentFolder(const QString& folder);

    bool busy() const { return _busy; }

    QString status() const { return _status; }

    Q_INVOKABLE void check();

signals:
    void automaticChanged();
    void pausedChanged();
    void currentFolderChanged();
    void statusChanged();
    /// New data is in AirspaceMonitor::updateFolder()
    void updated();

private:
    void _checkIfDue();
    void _remoteChecked(AirspaceFetcher::Code code, const QString& detail, const AirspaceCore::Fingerprint& remote);
    void _downloadFinished(const AirspaceFetcher::Outcome& outcome);
    void _fail(AirspaceFetcher::Code code, const QString& detail);
    void _setStatus(bool busy, const QString& status);

    AirspaceFetcher _fetcher;
    QTimer _dueTimer;
    QDeadlineTimer _nextCheck;
    AirspaceCore::InstalledInfo _current;
    QString _currentFolder;
    QString _status;
    bool _automatic = false;
    bool _paused = false;
    bool _busy = false;
};
