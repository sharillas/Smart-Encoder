#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// Ficheiro de uma release no GitHub (instalador ou portatil).
struct ReleaseAsset {
    QString name;
    QString url;       // browser_download_url (https://github.com/...)
    qint64 size = 0;
    QString sha256;    // "digest" do GitHub (hex), pode vir vazio
    bool isValid() const { return !url.isEmpty() && size > 0; }
};

// Verifica no GitHub se ha uma versao mais recente (release) do Smart Encoder.
// Fire-and-forget; falha em silencio se nao houver internet.
class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit UpdateChecker(QObject *parent = nullptr);

    // Consulta a ultima release e compara com 'currentVersion' (ex.: "2.11.0").
    void check(const QString &currentVersion);

    // Ficheiros da ultima release (validos depois de updateAvailable).
    ReleaseAsset installer() const { return m_installer; }
    ReleaseAsset portable() const { return m_portable; }

signals:
    // Ha uma versao mais recente disponivel.
    void updateAvailable(const QString &latestVersion, const QString &releaseUrl);
    // A versao instalada e a mais recente (ou mais nova que a publicada).
    void upToDate(const QString &latestVersion);
    // Sem internet / GitHub indisponivel / resposta invalida.
    void checkFailed();

private:
    QNetworkAccessManager *m_nam = nullptr;
    QString m_current;
    ReleaseAsset m_installer, m_portable;
};
