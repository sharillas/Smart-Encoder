#include "SysMonitor.h"

#include <QTimer>

#ifdef Q_OS_WIN
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <vector>
#pragma comment(lib, "pdh.lib")

struct SysMonitor::Priv
{
    bool first = true;
    ULARGE_INTEGER prevIdle{}, prevKernel{}, prevUser{};
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER gpuCounter = nullptr;
    bool gpuOk = false;
};

static ULARGE_INTEGER toUli(const FILETIME &ft)
{
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return u;
}
#else
struct SysMonitor::Priv { bool first = true; };
#endif

SysMonitor::SysMonitor(QObject *parent) : QObject(parent), d(new Priv)
{
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &SysMonitor::tick);

#ifdef Q_OS_WIN
    if (PdhOpenQueryW(nullptr, 0, &d->query) == ERROR_SUCCESS) {
        // Soma da utilizacao do motor 3D da GPU (todos os processos).
        if (PdhAddEnglishCounterW(d->query,
                L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0,
                &d->gpuCounter) == ERROR_SUCCESS) {
            PdhCollectQueryData(d->query);   // primeira recolha (base)
            d->gpuOk = true;
        }
    }
#endif
}

SysMonitor::~SysMonitor()
{
#ifdef Q_OS_WIN
    if (d->query)
        PdhCloseQuery(d->query);
#endif
    delete d;
}

void SysMonitor::start(int intervalMs)
{
    tick();
    m_timer->start(intervalMs);
}

void SysMonitor::tick()
{
#ifdef Q_OS_WIN
    int cpu = 0, ram = 0, gpu = -1;

    // CPU (GetSystemTimes: kernel inclui idle).
    FILETIME idleFt, kernelFt, userFt;
    if (GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        const ULARGE_INTEGER idle = toUli(idleFt), kernel = toUli(kernelFt), user = toUli(userFt);
        if (!d->first) {
            const quint64 dIdle = idle.QuadPart - d->prevIdle.QuadPart;
            const quint64 dKernel = kernel.QuadPart - d->prevKernel.QuadPart;
            const quint64 dUser = user.QuadPart - d->prevUser.QuadPart;
            const quint64 total = dKernel + dUser;   // kernel ja inclui idle
            if (total > 0) {
                const double busy = double(total - dIdle) / double(total);
                cpu = int(busy * 100.0 + 0.5);
                if (cpu < 0) cpu = 0;
                if (cpu > 100) cpu = 100;
            }
        }
        d->prevIdle = idle;
        d->prevKernel = kernel;
        d->prevUser = user;
    }

    // RAM (percentagem de carga).
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms))
        ram = int(ms.dwMemoryLoad);

    // GPU (PDH, motor 3D).
    if (d->gpuOk && PdhCollectQueryData(d->query) == ERROR_SUCCESS) {
        DWORD bufSize = 0, count = 0;
        PDH_STATUS st = PdhGetFormattedCounterArrayW(d->gpuCounter, PDH_FMT_DOUBLE,
                                                     &bufSize, &count, nullptr);
        if (st == PDH_MORE_DATA && bufSize > 0) {
            std::vector<BYTE> buf(bufSize);
            auto *items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buf.data());
            if (PdhGetFormattedCounterArrayW(d->gpuCounter, PDH_FMT_DOUBLE,
                                             &bufSize, &count, items) == ERROR_SUCCESS) {
                double sum = 0.0;
                for (DWORD i = 0; i < count; ++i)
                    sum += items[i].FmtValue.doubleValue;
                if (sum < 0.0) sum = 0.0;
                if (sum > 100.0) sum = 100.0;
                gpu = int(sum + 0.5);
            }
        } else if (st == ERROR_SUCCESS) {
            gpu = 0;
        }
    }

    d->first = false;
    emit sample(cpu, ram, gpu);
#else
    emit sample(0, 0, -1);
#endif
}
