// Copyright (c) 2014-2024, The Monero Project
//
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without modification, are
// permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this list of
//    conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice, this list
//    of conditions and the following disclaimer in the documentation and/or other
//    materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors may be
//    used to endorse or promote products derived from this software without specific
//    prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL
// THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "P2PoolManager.h"
#include <QElapsedTimer>
#include <QFile>
#include <QMutexLocker>
#include <QFileInfo>
#include <QDir>
#include <QDebug>
#include <QUrl>
#include <QtConcurrent/QtConcurrent>
#include <QApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QMap>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>

#if defined(Q_OS_MACOS) && defined(__aarch64__) && !defined(Q_OS_MACOS_AARCH64)
#define Q_OS_MACOS_AARCH64
#endif

void P2PoolManager::download() {
    m_scheduler.run([this] { emit p2poolDownloadFailure(BinaryNotAvailable); });
}

void P2PoolManager::update() {
    m_scheduler.run([this] { emit p2poolDownloadFailure(BinaryNotAvailable); });
}

void P2PoolManager::checkForUpdates() {
    m_scheduler.run([this] { emit p2poolUpdateCheckFailure(); });
}

bool P2PoolManager::isInstalled() const {
    if (!QFileInfo(m_p2pool).isFile())
    {
        return false;
    }
    return true;
}

QString P2PoolManager::currentVersion() const {
    QFile versionFile(m_p2poolPath + "/p2pool-salvium.version");
    if (versionFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString version = QString::fromUtf8(versionFile.readAll()).trimmed();
        if (!version.isEmpty()) {
            return version;
        }
    }

    if (!isInstalled()) {
        return "not installed";
    }

    QProcess versionProcess;
    versionProcess.start(m_p2pool, {"--version"});
    if (versionProcess.waitForFinished(3000)) {
        const QString output = QString::fromUtf8(versionProcess.readAllStandardOutput())
            + QString::fromUtf8(versionProcess.readAllStandardError());
        const QRegularExpression versionRegex("(v\\d+\\.\\d+)");
        const QRegularExpressionMatch match = versionRegex.match(output);
        if (match.hasMatch()) {
            return match.captured(1);
        }
    }

    return "unknown";
}

void P2PoolManager::getStatus() {
    constexpr qint64 maxStatsSize = 64 * 1024;
    QString statsPath = m_p2poolPath + "/stats/local/miner";
    bool status = true;
    if (!QFileInfo(statsPath).isFile() || !started)
    {
        status = started;
        emit p2poolStatus(status, 0);
        return;
    }
    QFile statsFile(statsPath);
    if (statsFile.size() < 0 || statsFile.size() > maxStatsSize ||
        !statsFile.open(QIODevice::ReadOnly)) {
        emit p2poolStatus(false, 0);
        return;
    }
    const QByteArray data = statsFile.read(maxStatsSize + 1);
    statsFile.close();
    QJsonParseError parseError;
    QJsonDocument json = QJsonDocument::fromJson(data, &parseError);
    if (data.size() > maxStatsSize || parseError.error != QJsonParseError::NoError ||
        !json.isObject()) {
        emit p2poolStatus(false, 0);
        return;
    }
    QJsonObject jsonObj = json.object();
    int hashrate = jsonObj.value("current_hashrate").toInt();
    emit p2poolStatus(status, hashrate);
    return;
}

bool P2PoolManager::start(const QString &flags, const QString &address, const QString &chain, const QString &threads)
{
    // prepare command line arguments and pass to p2pool
    QStringList arguments;

    // Custom startup flags for p2pool
    foreach (const QString &str, flags.split(" ")) {
          if (!str.isEmpty())
            arguments << str;
    }

    if (!arguments.contains("--local-api")) {
        arguments << "--local-api";
    }

    if (!arguments.contains("--data-api")) {
        QDir dir;
        QString dirName = m_p2poolPath + "/stats/";
        QDir statsDir(dirName);
        if (dir.exists(dirName)) {
            statsDir.removeRecursively();
        }
        dir.mkdir(dirName);
        arguments << "--data-api" << dirName;
    }

    if (!arguments.contains("--start-mining")) {
        arguments << "--start-mining" << threads;
    }

    if (chain == "nano") {
        arguments << "--nano";
    }

    if (chain == "mini") {
        arguments << "--mini";
    }

    if (!arguments.contains("--wallet")) {
        arguments << "--wallet" << address;
    }

    qDebug() << "starting p2pool " + m_p2pool;

    QMutexLocker locker(&m_p2poolMutex);

    if (m_p2poold && m_p2poold->state() != QProcess::NotRunning) {
        return true;
    }

    m_p2poold.reset(new QProcess(this));
    connect(m_p2poold.get(), qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) {
                started = false;
                emit p2poolStatus(false, 0);
            });

    // Set program parameters
    m_p2poold->setProgram(m_p2pool);
    m_p2poold->setArguments(arguments);
    m_p2poold->setWorkingDirectory(m_p2poolPath);
    m_p2poold->setStandardOutputFile(QProcess::nullDevice());
    m_p2poold->setStandardErrorFile(QProcess::nullDevice());

    // Start p2pool
    m_p2poold->start();
    started = m_p2poold->waitForStarted(5000);

    if (!started) {
        qDebug() << "P2Pool start error: " + m_p2poold->errorString();
        emit p2poolStartFailure();
        return false;
    }

    return true;
}

void P2PoolManager::exit()
{
    qDebug("P2PoolManager: exit()");
    {
        QMutexLocker locker(&m_p2poolMutex);
        if (m_p2poold && m_p2poold->state() != QProcess::NotRunning) {
            m_p2poold->terminate();
            if (!m_p2poold->waitForFinished(5000)) {
                m_p2poold->kill();
                m_p2poold->waitForFinished(5000);
            }
        }

        started = false;
        m_p2poold.reset();
    }

    QString dirName = m_p2poolPath + "/stats/";
    QDir dir(dirName);
    dir.removeRecursively();
    emit p2poolStatus(false, 0);
}

P2PoolManager::P2PoolManager(QObject *parent)
    : QObject(parent)
    , m_scheduler(this)
{
    started = false;
    const QString bundledPath = QApplication::applicationDirPath();
    const QString writablePath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/p2pool";
#ifdef Q_OS_WIN
    const QString executableName = "p2pool-salvium.exe";
#elif defined(Q_OS_UNIX)
    const QString executableName = "p2pool-salvium";
#endif
    if (QFileInfo(bundledPath + "/" + executableName).isFile()) {
        m_p2poolPath = bundledPath;
    } else {
        m_p2poolPath = writablePath;
        QDir().mkpath(m_p2poolPath);
    }
    m_p2pool = m_p2poolPath + "/" + executableName;
    if (m_p2pool.length() == 0) {
        qCritical() << "no p2pool binary defined for current platform";
    }
}

P2PoolManager::~P2PoolManager() {
    m_scheduler.shutdownWaitForFinished();
}
