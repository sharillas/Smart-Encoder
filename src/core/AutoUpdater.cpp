#include "AutoUpdater.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

AutoUpdater::AutoUpdater(QObject *parent) : QObject(parent) {}

AutoUpdater::~AutoUpdater()
{
    cancel();
}

bool AutoUpdater::isInstalledCopy()
{
    // O Inno Setup deixa o desinstalador junto ao executavel.
    return QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/unins000.exe"));
}

QString AutoUpdater::downloadDir()
{
    if (!isInstalledCopy()) {
        // Portatil: ao lado da pasta SmartEncoder (onde o utilizador a extraiu).
        QDir d(QCoreApplication::applicationDirPath());
        d.cdUp();
        return d.absolutePath();
    }
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation)
           + QStringLiteral("/SmartEncoder-update");
}

void AutoUpdater::cancel()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_file) {
        m_file->close();
        m_file->remove();
        delete m_file;
        m_file = nullptr;
    }
}

bool AutoUpdater::verify(const QString &file, const ReleaseAsset &a, QString *why) const
{
    QFile f(file);
    if (f.size() != a.size) {
        if (why)
            *why = QStringLiteral("tamanho errado (%1 de %2 bytes)").arg(f.size()).arg(a.size);
        return false;
    }
    if (a.sha256.isEmpty())
        return true;   // release sem digest: so o tamanho
    if (!f.open(QIODevice::ReadOnly)) {
        if (why)
            *why = QStringLiteral("não foi possível ler o ficheiro");
        return false;
    }
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    const QString got = QString::fromLatin1(h.result().toHex());
    if (got != a.sha256) {
        if (why)
            *why = QStringLiteral("SHA-256 não confere");
        return false;
    }
    return true;
}

void AutoUpdater::download(const ReleaseAsset &asset)
{
    if (m_reply || !asset.isValid())
        return;
    m_asset = asset;
    m_ready.clear();
    QDir().mkpath(downloadDir());
    const QString target = QDir(downloadDir()).filePath(asset.name);

    // Ja descarregado (e valido) numa sessao anterior?
    if (QFileInfo::exists(target) && verify(target, asset, nullptr)) {
        m_ready = target;
        emit progress(100);
        emit ready(target);
        return;
    }

    m_file = new QFile(target + QStringLiteral(".part"));
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        delete m_file;
        m_file = nullptr;
        emit failed(QStringLiteral("não foi possível escrever em %1").arg(downloadDir()));
        return;
    }
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(asset.url)};
    req.setRawHeader("User-Agent", "SmartEncoder-AutoUpdate");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);   // GitHub -> CDN (https)
    req.setTransferTimeout(60000);
    m_reply = m_nam->get(req);

    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        if (m_file && m_reply)
            m_file->write(m_reply->readAll());
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        if (total <= 0)
            total = m_asset.size;
        if (total > 0)
            emit progress(int(got * 100 / total));
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, target] {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->deleteLater();
        if (!m_file)
            return;
        m_file->write(r->readAll());
        m_file->close();
        const QString part = m_file->fileName();
        delete m_file;
        m_file = nullptr;

        if (r->error() != QNetworkReply::NoError) {
            QFile::remove(part);
            emit failed(QStringLiteral("download falhou: %1").arg(r->errorString()));
            return;
        }
        QString why;
        if (!verify(part, m_asset, &why)) {
            QFile::remove(part);
            emit failed(QStringLiteral("ficheiro descarregado inválido (%1)").arg(why));
            return;
        }
        QFile::remove(target);
        if (!QFile::rename(part, target)) {
            emit failed(QStringLiteral("não foi possível guardar %1").arg(target));
            return;
        }
        m_ready = target;
        emit progress(100);
        emit ready(target);
    });
}

bool AutoUpdater::launchInstaller(QString *error)
{
    if (m_ready.isEmpty() || !QFileInfo::exists(m_ready)) {
        if (error)
            *error = QStringLiteral("instalador não disponível");
        return false;
    }
    // Silencioso; fecha a app se ainda estiver aberta; nao corre o assistente do
    // codec NotchLC (ja instalado); no fim o instalador volta a abrir o Smart Encoder.
    const QString log = QDir(downloadDir()).filePath(QStringLiteral("install.log"));
    const QString params = QStringLiteral(
        "/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS "
        "/MERGETASKS=\"!notchcodec\" /LOG=\"%1\"").arg(QDir::toNativeSeparators(log));

    if (qEnvironmentVariableIsSet("SMARTENCODER_UPDATE_DRYRUN")) {
        QFile f(QDir(downloadDir()).filePath(QStringLiteral("dryrun.txt")));
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            QTextStream(&f) << QDir::toNativeSeparators(m_ready) << ' ' << params << '\n';
        return true;
    }
#ifdef Q_OS_WIN
    // ShellExecuteEx (e nao CreateProcess/QProcess): o instalador pede elevacao (UAC).
    const std::wstring file = QDir::toNativeSeparators(m_ready).toStdWString();
    const std::wstring args = params.toStdWString();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC;
    sei.lpVerb = L"open";
    sei.lpFile = file.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        const DWORD e = GetLastError();
        if (error)
            *error = (e == ERROR_CANCELLED)
                         ? QStringLiteral("instalação cancelada (pedido de administrador recusado)")
                         : QStringLiteral("não foi possível iniciar o instalador (erro %1)").arg(e);
        return false;
    }
    return true;
#else
    if (error)
        *error = QStringLiteral("só disponível no Windows");
    return false;
#endif
}
