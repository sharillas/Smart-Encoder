#include "MpvApi.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>

#include <type_traits>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

QString MpvApi::dllPath()
{
    const QDir app(QCoreApplication::applicationDirPath());
    for (const QString &rel : {QStringLiteral("mpv/libmpv-2.dll"), QStringLiteral("libmpv-2.dll")}) {
        const QString p = app.filePath(rel);
        if (QFileInfo::exists(p))
            return p;
    }
    return {};
}

const MpvApi *MpvApi::get(QString *why)
{
    static MpvApi api;
    static bool tried = false, ok = false;
    static QString reason;
    if (!tried) {
        tried = true;
        const QString path = dllPath();
        if (path.isEmpty()) {
            reason = QStringLiteral("libmpv-2.dll não encontrada junto ao Smart Encoder.");
        } else {
#ifdef Q_OS_WIN
            // As dependencias (FFmpeg LGPL, libass, libplacebo...) estao na mesma pasta
            // que a libmpv (mpv\): carregar com o caminho completo e a pesquisa
            // "alterada" faz o Windows procura-las ali, sem as misturar com as do Qt.
            LoadLibraryExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()),
                           nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
#endif
            static QLibrary lib(path);
            if (!lib.load()) {
                reason = QStringLiteral("Não foi possível carregar o libmpv: %1").arg(lib.errorString());
            } else {
                bool all = true;
                auto res = [&](auto &fn, const char *name) {
                    fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
                    all = all && fn;
                };
                res(api.client_api_version, "mpv_client_api_version");
                res(api.create, "mpv_create");
                res(api.initialize, "mpv_initialize");
                res(api.terminate_destroy, "mpv_terminate_destroy");
                res(api.set_option_string, "mpv_set_option_string");
                res(api.set_property, "mpv_set_property");
                res(api.set_property_string, "mpv_set_property_string");
                res(api.get_property, "mpv_get_property");
                res(api.get_property_string, "mpv_get_property_string");
                res(api.command, "mpv_command");
                res(api.observe_property, "mpv_observe_property");
                res(api.wait_event, "mpv_wait_event");
                res(api.set_wakeup_callback, "mpv_set_wakeup_callback");
                res(api.free, "mpv_free");
                res(api.error_string, "mpv_error_string");
                if (!all) {
                    reason = QStringLiteral("libmpv incompleto (faltam funções).");
                } else if ((api.client_api_version() >> 16) != (MPV_CLIENT_API_VERSION >> 16)) {
                    reason = QStringLiteral("Versão do libmpv incompatível (API %1, esperado %2.x).")
                                 .arg(api.client_api_version() >> 16)
                                 .arg(MPV_CLIENT_API_VERSION >> 16);
                } else {
                    ok = true;
                }
            }
        }
    }
    if (why)
        *why = reason;
    return ok ? &api : nullptr;
}
