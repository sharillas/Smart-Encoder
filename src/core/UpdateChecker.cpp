#include "UpdateChecker.h"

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
