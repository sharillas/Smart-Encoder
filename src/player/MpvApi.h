#pragma once

// Carregamento dinamico do libmpv (libmpv-2.dll junto ao executavel).
// Sem a DLL o Smart Encoder funciona na mesma; so o separador PLAYER fica indisponivel.
// Headers: include/mpv/client.h do fork github.com/sharillas/mpv (API 2.x).

#include <QString>

#include <mpv/client.h>

struct MpvApi {
    decltype(&mpv_client_api_version) client_api_version = nullptr;
    decltype(&mpv_create) create = nullptr;
    decltype(&mpv_initialize) initialize = nullptr;
    decltype(&mpv_terminate_destroy) terminate_destroy = nullptr;
    decltype(&mpv_set_option_string) set_option_string = nullptr;
    decltype(&mpv_set_property) set_property = nullptr;
    decltype(&mpv_set_property_string) set_property_string = nullptr;
    decltype(&mpv_get_property) get_property = nullptr;
    decltype(&mpv_get_property_string) get_property_string = nullptr;
    decltype(&mpv_command) command = nullptr;
    decltype(&mpv_observe_property) observe_property = nullptr;
    decltype(&mpv_wait_event) wait_event = nullptr;
    decltype(&mpv_set_wakeup_callback) set_wakeup_callback = nullptr;
    decltype(&mpv_free) free = nullptr;
    decltype(&mpv_error_string) error_string = nullptr;

    // Carrega uma vez; devolve nullptr (e o motivo em *why) se nao houver DLL utilizavel.
    static const MpvApi *get(QString *why = nullptr);
    static QString dllPath();
};
