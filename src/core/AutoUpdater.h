#pragma once

#include <QObject>
#include <QString>

#include "UpdateChecker.h"

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

// Atualizacao automatica: descarrega o instalador da ultima release do GitHub,
// verifica tamanho + SHA-256 e lanca-o em modo silencioso (o instalador volta a
// abrir o Smart Encoder no fim). Na versao portatil so descarrega.
class AutoUpdater : public QObject
{
    Q_OBJECT
public:
    explicit AutoUpdater(QObject *parent = nullptr);
    ~AutoUpdater() override;

    // Instalado (com desinstalador) ou portatil?
    static bool isInstalledCopy();
    // Pasta onde ficam os descarregamentos de atualizacao.
    static QString downloadDir();

    void download(const ReleaseAsset &asset);
    void cancel();
    bool isBusy() const { return m_reply != nullptr; }
    QString readyFile() const { return m_ready; }

    // Lanca o instalador em silencio (pede UAC). true se arrancou; a app deve fechar.
    // SMARTENCODER_UPDATE_DRYRUN=1: so regista o comando (testes).
    bool launchInstaller(QString *error = nullptr);

signals:
    void progress(int pct);
    void ready(const QString &file);
    void failed(const QString &reason);

private:
    bool verify(const QString &file, const ReleaseAsset &a, QString *why) const;

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    QFile *m_file = nullptr;
    ReleaseAsset m_asset;
    QString m_ready;
};
