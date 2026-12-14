#include "Settings.h"

Settings &Settings::instance()
{
    static Settings s;
    return s;
}

// SMARTENCODER_SETTINGS=<ficheiro.ini>: perfil isolado (testes automaticos),
// sem tocar nas definicoes guardadas no registo.
static QSettings *makeSettings()
{
    const QString ini = qEnvironmentVariable("SMARTENCODER_SETTINGS");
    if (!ini.isEmpty())
        return new QSettings(ini, QSettings::IniFormat);
    return new QSettings(QStringLiteral("Smart"), QStringLiteral("Smart Encoder"));
}

Settings::Settings()
    : m_ptr(makeSettings()), m_s(*m_ptr)
{
}

QString Settings::ffmpegPath() const { return m_s.value("ffmpegPath").toString(); }
void Settings::setFfmpegPath(const QString &v) { m_s.setValue("ffmpegPath", v); }

QString Settings::ffprobePath() const { return m_s.value("ffprobePath").toString(); }
void Settings::setFfprobePath(const QString &v) { m_s.setValue("ffprobePath", v); }

QString Settings::codec() const { return m_s.value("codec", "hap").toString(); }
void Settings::setCodec(const QString &v) { m_s.setValue("codec", v); }

QString Settings::quality() const { return m_s.value("quality", "medium").toString(); }
void Settings::setQuality(const QString &v) { m_s.setValue("quality", v); }

QString Settings::notchProcessor() const { return m_s.value("notchProcessor").toString(); }
void Settings::setNotchProcessor(const QString &v) { m_s.setValue("notchProcessor", v); }

int Settings::notchQuality() const { return m_s.value("notchQuality", 500).toInt(); }
void Settings::setNotchQuality(int v) { m_s.setValue("notchQuality", v); }

QString Settings::outputDir() const { return m_s.value("outputDir").toString(); }
void Settings::setOutputDir(const QString &v) { m_s.setValue("outputDir", v); }

QString Settings::sampleRate() const { return m_s.value("sampleRate", "48000").toString(); }
void Settings::setSampleRate(const QString &v) { m_s.setValue("sampleRate", v); }

QString Settings::bitDepth() const { return m_s.value("bitDepth", "pcm_s24le").toString(); }
void Settings::setBitDepth(const QString &v) { m_s.setValue("bitDepth", v); }

QString Settings::audioMode() const { return m_s.value("audioMode", "embed").toString(); }
void Settings::setAudioMode(const QString &v) { m_s.setValue("audioMode", v); }

QString Settings::outputFps() const { return m_s.value("outputFps", "original").toString(); }
void Settings::setOutputFps(const QString &v) { m_s.setValue("outputFps", v); }

QString Settings::importFps() const { return m_s.value("importFps", "60").toString(); }
void Settings::setImportFps(const QString &v) { m_s.setValue("importFps", v); }

QString Settings::alleyPath() const { return m_s.value("alleyPath").toString(); }
void Settings::setAlleyPath(const QString &v) { m_s.setValue("alleyPath", v); }

QString Settings::outputBits() const { return m_s.value("outputBits", "orig").toString(); }
void Settings::setOutputBits(const QString &v) { m_s.setValue("outputBits", v); }

QString Settings::colorRange() const { return m_s.value("colorRange", "orig").toString(); }
void Settings::setColorRange(const QString &v) { m_s.setValue("colorRange", v); }

QString Settings::colorSpace() const { return m_s.value("colorSpace", "orig").toString(); }
void Settings::setColorSpace(const QString &v) { m_s.setValue("colorSpace", v); }

bool Settings::deband() const { return m_s.value("deband", false).toBool(); }
void Settings::setDeband(bool v) { m_s.setValue("deband", v); }

QString Settings::downloadDir() const { return m_s.value("downloadDir").toString(); }
void Settings::setDownloadDir(const QString &v) { m_s.setValue("downloadDir", v); }

QString Settings::downloadFormat() const { return m_s.value("downloadFormat", "both").toString(); }
void Settings::setDownloadFormat(const QString &v) { m_s.setValue("downloadFormat", v); }

QString Settings::downloadRes() const { return m_s.value("downloadRes", "max").toString(); }
void Settings::setDownloadRes(const QString &v) { m_s.setValue("downloadRes", v); }

QString Settings::lastInputDir() const { return m_s.value("lastInputDir").toString(); }
void Settings::setLastInputDir(const QString &v) { m_s.setValue("lastInputDir", v); }

bool Settings::sidebarVisible() const { return m_s.value("sidebarVisible", true).toBool(); }
void Settings::setSidebarVisible(bool v) { m_s.setValue("sidebarVisible", v); }

int Settings::sidebarWidth() const { return m_s.value("sidebarWidth", 400).toInt(); }
void Settings::setSidebarWidth(int v) { m_s.setValue("sidebarWidth", v); }

bool Settings::autoUpdate() const { return m_s.value("autoUpdate", true).toBool(); }
void Settings::setAutoUpdate(bool v) { m_s.setValue("autoUpdate", v); }
