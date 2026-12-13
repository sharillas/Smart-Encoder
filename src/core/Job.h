#pragma once

#include <QString>

#include "EditList.h"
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

    // Importacao de sequencia de imagens (TIFF/PNG/JPEG numerados -> video).
    bool isSequence = false;
    QString seqPattern;       // padrao ffmpeg (ex.: C:\seq\frame_%04d.tiff)
    int seqStart = 0;         // primeiro numero da sequencia
    int seqCount = 0;         // nº de frames
    QString displayName;      // nome a mostrar na fila (sequencias)

    bool isImage = false;     // imagem unica (PNG/JPEG...) -> vetorizar para SVG

    EditList edit;            // separador EDITOR: IN/OUT + cortes no meio
};
