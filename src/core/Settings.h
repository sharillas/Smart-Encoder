#pragma once

#include <QSettings>

#include <memory>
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

    QString codec() const;                   // id do codec de saida (ver Codecs)
    void setCodec(const QString &v);

    QString quality() const;                 // "normal" | "medium" | "high"
    void setQuality(const QString &v);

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

    QString audioMode() const;              // "embed" | "separate" (HAP/NotchLC forcam "separate")
    void setAudioMode(const QString &v);

    QString outputFps() const;              // "original" | "24" | "25" | "30" | "50" | "60"
    void setOutputFps(const QString &v);

    QString importFps() const;              // fps de entrada p/ sequencias de imagens (default 60)
    void setImportFps(const QString &v);

    QString alleyPath() const;              // caminho manual p/ o Resolume Alley.exe (DXV alpha)
    void setAlleyPath(const QString &v);

    QString outputBits() const;             // "orig" | "8" | "10"
    void setOutputBits(const QString &v);

    QString colorRange() const;             // "orig" | "full" | "limited"
    void setColorRange(const QString &v);

    QString colorSpace() const;             // "orig" | "bt709" | "bt2020"
    void setColorSpace(const QString &v);

    bool deband() const;                    // reduzir banding (gradfun)
    void setDeband(bool v);

    QString downloadDir() const;            // pasta de downloads (yt-dlp)
    void setDownloadDir(const QString &v);

    QString downloadFormat() const;         // "both" | "audio" | "video"
    void setDownloadFormat(const QString &v);

    QString downloadRes() const;            // "max" | "2160" | "1440" | "1080" | "720" | "480"
    void setDownloadRes(const QString &v);

    QString lastInputDir() const;
    void setLastInputDir(const QString &v);

    bool sidebarVisible() const;            // barra lateral de definicoes aberta?
    void setSidebarVisible(bool v);

    int sidebarWidth() const;               // largura da barra lateral (px)
    void setSidebarWidth(int v);

    bool autoUpdate() const;                // descarregar e instalar novas versoes sozinho
    void setAutoUpdate(bool v);

private:
    Settings();
    std::unique_ptr<QSettings> m_ptr;   // registo, ou .ini se SMARTENCODER_SETTINGS
    QSettings &m_s;
};
