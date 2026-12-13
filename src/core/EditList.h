#pragma once

#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>

// Trecho de tempo [a, b) em segundos.
struct Segment {
    double a = 0.0;
    double b = 0.0;
    double length() const { return b - a; }
};

// Edicao de um item da fila: ponto de entrada (IN), ponto de saida (OUT) e
// trechos removidos do meio. O que fica = [IN, OUT] menos os cortes.
struct EditList {
    double in = 0.0;
    double out = -1.0;           // < 0 = ate ao fim
    QVector<Segment> cuts;       // trechos a remover (podem sobrepor-se)

    bool isEmpty() const { return in <= 0.0 && out < 0.0 && cuts.isEmpty(); }
    void clear() { *this = EditList(); }

    // Trechos a manter, ordenados e sem sobreposicao. Vazio = nada a cortar
    // (o ficheiro inteiro) OU edicao que nao deixa nada (ver keptDuration).
    QVector<Segment> keep(double duration) const
    {
        if (duration <= 0.0)
            return {};
        const double eps = 1e-6;
        double a0 = std::clamp(in, 0.0, duration);
        double b0 = out < 0.0 ? duration : std::clamp(out, 0.0, duration);
        if (b0 - a0 < eps)
            return {};
        QVector<Segment> c = cuts;
        std::sort(c.begin(), c.end(), [](const Segment &x, const Segment &y) { return x.a < y.a; });
        QVector<Segment> res;
        double cur = a0;
        for (const Segment &s : c) {
            const double sa = std::max(s.a, a0), sb = std::min(s.b, b0);
            if (sb - sa < eps)
                continue;
            if (sa - cur > eps)
                res.append({cur, sa});
            cur = std::max(cur, sb);
        }
        if (b0 - cur > eps)
            res.append({cur, b0});
        return res;
    }

    // Ha algo a cortar (comparado com o ficheiro inteiro)?
    bool isActive(double duration) const
    {
        if (isEmpty() || duration <= 0.0)
            return false;
        const QVector<Segment> k = keep(duration);
        return !(k.size() == 1 && k.first().a <= 1e-6 && k.first().b >= duration - 1e-6);
    }

    double keptDuration(double duration) const
    {
        if (!isActive(duration))
            return duration;
        double t = 0.0;
        for (const Segment &s : keep(duration))
            t += s.length();
        return t;
    }
};

// 83.4 -> "01:23.400"   (horas so quando existem: "1:02:03.000")
inline QString fmtTime(double sec, bool ms = true)
{
    if (sec < 0 || !std::isfinite(sec))
        sec = 0;
    const qint64 totalMs = qint64(std::llround(sec * 1000.0));
    const qint64 h = totalMs / 3600000, m = (totalMs / 60000) % 60, s = (totalMs / 1000) % 60,
                 f = totalMs % 1000;
    QString r = h > 0 ? QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0'))
                            .arg(s, 2, 10, QLatin1Char('0'))
                      : QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0'))
                            .arg(s, 2, 10, QLatin1Char('0'));
    if (ms)
        r += QStringLiteral(".%1").arg(f, 3, 10, QLatin1Char('0'));
    return r;
}
