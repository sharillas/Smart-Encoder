#include "UpdateChecker.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStringList>
#include <QUrl>

namespace {
// Compara "a" vs "b" no formato X.Y.Z. Devolve >0 se a>b, 0 se igual, <0 se a<b.
int compareVersions(const QString &a, const QString &b)
{
    const QStringList pa = a.split('.');
    const QStringList pb = b.split('.');
    const int n = qMax(pa.size(), pb.size());
    for (int i = 0; i < n; ++i) {
        const int va = i < pa.size() ? pa.at(i).toInt() : 0;
        const int vb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (va != vb)
            return va - vb;
    }
    return 0;
}

QString cleanTag(QString t)
{
    t = t.trimmed();
    if (t.startsWith('v') || t.startsWith('V'))
        t.remove(0, 1);
    return t;
}
}

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent) {}

void UpdateChecker::check(const QString &currentVersion)
{
    m_current = cleanTag(currentVersion);
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);

    QNetworkRequest req(QUrl(QStringLiteral(
        "https://api.github.com/repos/sharillas/Smart-Encoder/releases/latest")));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "SmartEncoder-UpdateCheck");
    req.setTransferTimeout(8000);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFailed();   // sem internet / erro
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            emit checkFailed();
            return;
        }
        const QJsonObject o = doc.object();
        const QString tag = cleanTag(o.value(QStringLiteral("tag_name")).toString());

        // Instalador e portatil da release (so URLs do proprio repo, por seguranca).
        m_installer = m_portable = ReleaseAsset();
        for (const QJsonValue &v : o.value(QStringLiteral("assets")).toArray()) {
            const QJsonObject a = v.toObject();
            ReleaseAsset r;
            r.name = a.value(QStringLiteral("name")).toString();
            r.url = a.value(QStringLiteral("browser_download_url")).toString();
            r.size = qint64(a.value(QStringLiteral("size")).toDouble());
            const QString dg = a.value(QStringLiteral("digest")).toString();
            if (dg.startsWith(QLatin1String("sha256:")))
                r.sha256 = dg.mid(7).toLower();
            if (!r.url.startsWith(QLatin1String(
                    "https://github.com/sharillas/Smart-Encoder/releases/download/")))
                continue;
            if (r.name.startsWith(QLatin1String("SmartEncoder-Setup-"))
                && r.name.endsWith(QLatin1String(".exe")))
                m_installer = r;
            else if (r.name.contains(QLatin1String("-portable"))
                     && r.name.endsWith(QLatin1String(".exe")))
                m_portable = r;
        }
        QString url = o.value(QStringLiteral("html_url")).toString();
        if (url.isEmpty())
            url = QStringLiteral("https://github.com/sharillas/Smart-Encoder/releases/latest");
        if (tag.isEmpty())
            emit checkFailed();
        else if (compareVersions(tag, m_current) > 0)
            emit updateAvailable(tag, url);
        else
            emit upToDate(tag);
    });
}
