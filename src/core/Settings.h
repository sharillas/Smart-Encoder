#pragma once

#include <QSettings>
#include <QString>

// Configuracao persistente (QSettings).
class Settings
{
public:
    static Settings &instance();

    QString ffmpegPath() const;
    void setFfmpegPath(const QString &v);

    QString ffprobePath() const;
    void setFfprobePath(const QString &v);

    QString notchProcessor() const;         // NotchLC Processor (APT) .exe
    void setNotchProcessor(const QString &v);

    int notchQuality() const;               // 0..1000
    void setNotchQuality(int v);

    QString outputDir() const;
    void setOutputDir(const QString &v);

    QString sampleRate() const;             // "48000" | "44100" | "96000"
    void setSampleRate(const QString &v);

    QString bitDepth() const;               // pcm_s16le | pcm_s24le | pcm_s32le
    void setBitDepth(const QString &v);

    QString lastInputDir() const;
    void setLastInputDir(const QString &v);

private:
    Settings();
    QSettings m_s;
};
