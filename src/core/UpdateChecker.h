#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// Verifica no GitHub se ha uma versao mais recente (release) do Smart Encoder.
// Fire-and-forget; falha em silencio se nao houver internet.
class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit UpdateChecker(QObject *parent = nullptr);

    // Consulta a ultima release e compara com 'currentVersion' (ex.: "2.11.0").
    void check(const QString &currentVersion);

signals:
    // Emitido so quando ha uma versao mais recente disponivel.
    void updateAvailable(const QString &latestVersion, const QString &releaseUrl);

private:
    QNetworkAccessManager *m_nam = nullptr;
    QString m_current;
};
