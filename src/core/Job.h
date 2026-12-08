#pragma once

#include <QString>

#include "Probe.h"

enum class JobState {
    Pending,
    Running,
    Done,
    Failed,
    Cancelled,
};

struct Job {
    QString input;
    JobState state = JobState::Pending;
    int progress = 0;         // 0..100
    QString message;          // estado legivel / erro
    QString wavOut;
    QString movOut;
    MediaInfo info;           // sondado ao adicionar (para estimativa e motor)
    bool probed = false;
};
