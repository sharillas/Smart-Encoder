// =====================================================================
// se_notchlc.exe  -  Encoder nativo NotchLC (Smart Encoder)
//
// Usa o codec VfW "VIDC.NLC1" (NotchLCCodec.dll) via ICCompress e escreve
// DIRETAMENTE o .mov final (QuickTime), sem AVI temporario nem remux.
//
// Porque nao AVI: a API VfW AVIFile so escreve AVI 1.0 (offsets de 32 bits)
// e acima de 4 GiB da a volta e sobrescreve o inicio do ficheiro SEM dar
// erro -> .mov com frames desalinhados (o Pixera mostra cinzento). Aqui o
// .mov usa 'mdat' e 'co64' de 64 bits, por isso nao ha limite de tamanho.
//
// A estrutura do .mov replica a que o Pixera ja aceita (a que o ffmpeg
// escrevia no remux): ftyp 'qt  ', stsd 'nclc' com glbl + colr nclc,
// 1 frame por chunk, timescale >= 10000.
//
// O Smart Encoder alimenta frames RGBA (bottom-up) pelo stdin.
// (O DIB e 32-bit BI_RGB mas o codec NLC1 le os bytes como RGBA.)
// Nao depende do Adobe nem de licenca Notch (APT).
//
//   se_notchlc.exe --check
//       -> 0 se o codec NotchLC abre para compressao; !=0 caso contrario.
//
//   se_notchlc.exe <W> <H> <fpsN> <fpsD> <quality> <out.mov>
//       -> le frames RGBA (W*H*4, bottom-up) do stdin, codifica NotchLC,
//          escreve <out.mov>. (quality e reservado; o NotchLC usa a sua
//          qualidade nativa constante.)
//
// Codigos de saida: 0 ok; 1 codec indisponivel; 4/5 formato; 6 abrir
// ficheiro; 10 sem frames; 11 sem memoria; 12 erro de escrita (disco cheio?).
// =====================================================================
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <vfw.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <io.h>
#include <fcntl.h>
#include <vector>
#pragma comment(lib, "vfw32.lib")

// ---------------------------------------------------------------- codec

static HMODULE loadCodec()
{
    const wchar_t *paths[] = {
        L"NotchLCCodec.dll",
        L"C:\\Windows\\System32\\NotchLCCodec.dll",
    };
    for (const wchar_t *p : paths) {
        HMODULE m = LoadLibraryW(p);
        if (m)
            return m;
    }
    return NULL;
}

static HIC openCompress(HMODULE *outMod)
{
    HMODULE m = loadCodec();
    if (outMod)
        *outMod = m;
    if (!m)
        return NULL;
    FARPROC dp = GetProcAddress(m, "DriverProc");
    if (!dp)
        return NULL;
    return ICOpenFunction(mmioFOURCC('v', 'i', 'd', 'c'),
                          mmioFOURCC('N', 'L', 'C', '1'),
                          ICMODE_COMPRESS, dp);
}

static int doCheck()
{
    HIC h = openCompress(NULL);
    if (!h) {
        fprintf(stderr, "NotchLC: codec indisponivel\n");
        return 1;
    }
    ICClose(h);
    fprintf(stderr, "NotchLC: codec OK\n");
    return 0;
}

// ---------------------------------------------------------------- MOV (QuickTime)

typedef std::vector<uint8_t> Buf;

static void u8(Buf &b, uint32_t v) { b.push_back((uint8_t)v); }
static void u16(Buf &b, uint32_t v) { u8(b, v >> 8); u8(b, v); }
static void u32(Buf &b, uint32_t v) { u16(b, v >> 16); u16(b, v); }
static void u64(Buf &b, uint64_t v) { u32(b, (uint32_t)(v >> 32)); u32(b, (uint32_t)v); }
static void tag(Buf &b, const char *t) { b.insert(b.end(), t, t + 4); }
static void zeros(Buf &b, size_t n) { b.insert(b.end(), n, 0); }
static void str(Buf &b, const char *s, size_t n) { b.insert(b.end(), s, s + n); }

static size_t boxBegin(Buf &b, const char *t)
{
    size_t p = b.size();
    u32(b, 0);
    tag(b, t);
    return p;
}
static void boxEnd(Buf &b, size_t p)
{
    const uint32_t sz = (uint32_t)(b.size() - p);
    b[p] = (uint8_t)(sz >> 24); b[p + 1] = (uint8_t)(sz >> 16);
    b[p + 2] = (uint8_t)(sz >> 8); b[p + 3] = (uint8_t)sz;
}
static void matrix(Buf &b)
{
    u32(b, 0x00010000); u32(b, 0); u32(b, 0);
    u32(b, 0); u32(b, 0x00010000); u32(b, 0);
    u32(b, 0); u32(b, 0); u32(b, 0x40000000);
}

static uint64_t gcd64(uint64_t a, uint64_t b)
{
    while (b) { uint64_t t = a % b; a = b; b = t; }
    return a ? a : 1;
}

static Buf buildMoov(int W, int H, uint32_t ts, uint32_t delta,
                     const std::vector<uint64_t> &offs, const std::vector<uint32_t> &sizes,
                     const Buf &extradata)
{
    const uint32_t n = (uint32_t)sizes.size();
    const uint64_t mediaDur = (uint64_t)n * delta;
    const uint32_t movieDur = (uint32_t)((mediaDur * 1000 + ts / 2) / ts);   // ms
    bool need64 = false;
    for (uint64_t o : offs)
        if (o > 0xFFFFFFFFull) { need64 = true; break; }

    Buf b;
    size_t moov = boxBegin(b, "moov");

    size_t mvhd = boxBegin(b, "mvhd");
    u32(b, 0); u32(b, 0); u32(b, 0);            // versao/flags, criacao, modificacao
    u32(b, 1000); u32(b, movieDur);              // timescale do filme (ms), duracao
    u32(b, 0x00010000); u16(b, 0x0100); zeros(b, 10);
    matrix(b); zeros(b, 24); u32(b, 2);          // next track id
    boxEnd(b, mvhd);

    size_t trak = boxBegin(b, "trak");
    size_t tkhd = boxBegin(b, "tkhd");
    u32(b, 0x00000003); u32(b, 0); u32(b, 0);    // v0, flags enabled|in movie
    u32(b, 1); u32(b, 0); u32(b, movieDur);      // track id, reservado, duracao
    zeros(b, 8); u16(b, 0); u16(b, 0); u16(b, 0); u16(b, 0);
    matrix(b);
    u32(b, (uint32_t)W << 16); u32(b, (uint32_t)H << 16);
    boxEnd(b, tkhd);

    size_t edts = boxBegin(b, "edts");
    size_t elst = boxBegin(b, "elst");
    u32(b, 0); u32(b, 1); u32(b, movieDur); u32(b, 0); u32(b, 0x00010000);
    boxEnd(b, elst);
    boxEnd(b, edts);

    size_t mdia = boxBegin(b, "mdia");
    size_t mdhd = boxBegin(b, "mdhd");
    u32(b, 0); u32(b, 0); u32(b, 0);
    u32(b, ts); u32(b, (uint32_t)mediaDur);
    u16(b, 0x7fff); u16(b, 0);
    boxEnd(b, mdhd);

    size_t hdlr = boxBegin(b, "hdlr");
    u32(b, 0); tag(b, "mhlr"); tag(b, "vide"); zeros(b, 12);
    u8(b, 12); str(b, "VideoHandler", 12);
    boxEnd(b, hdlr);

    size_t minf = boxBegin(b, "minf");
    size_t vmhd = boxBegin(b, "vmhd");
    u32(b, 0x00000001); u16(b, 0); u16(b, 0); u16(b, 0); u16(b, 0);
    boxEnd(b, vmhd);

    size_t hdlr2 = boxBegin(b, "hdlr");
    u32(b, 0); tag(b, "dhlr"); tag(b, "url "); zeros(b, 12);
    u8(b, 11); str(b, "DataHandler", 11);
    boxEnd(b, hdlr2);

    size_t dinf = boxBegin(b, "dinf");
    size_t dref = boxBegin(b, "dref");
    u32(b, 0); u32(b, 1);
    size_t url = boxBegin(b, "url ");
    u32(b, 0x00000001);                          // self-contained
    boxEnd(b, url);
    boxEnd(b, dref);
    boxEnd(b, dinf);

    size_t stbl = boxBegin(b, "stbl");

    size_t stsd = boxBegin(b, "stsd");
    u32(b, 0); u32(b, 1);
    size_t se = boxBegin(b, "nclc");             // sample entry NotchLC
    zeros(b, 6); u16(b, 1);                      // reservado, data ref index
    u16(b, 0); u16(b, 0); tag(b, "FFMP");        // versao, revisao, vendor
    u32(b, 0x200); u32(b, 0x200);                // qualidade temporal/espacial
    u16(b, (uint32_t)W); u16(b, (uint32_t)H);
    u32(b, 0x00480000); u32(b, 0x00480000);      // 72 dpi
    u32(b, 0); u16(b, 1);                        // data size, frames por amostra
    zeros(b, 32);                                // nome do compressor (vazio)
    u16(b, 0x20); u16(b, 0xffff);                // profundidade 32, sem tabela de cor
    size_t glbl = boxBegin(b, "glbl");           // extradata do codec (como no remux)
    b.insert(b.end(), extradata.begin(), extradata.end());
    boxEnd(b, glbl);
    size_t colr = boxBegin(b, "colr");
    tag(b, "nclc"); u16(b, 1); u16(b, 13); u16(b, 0);   // BT.709 / sRGB / RGB
    boxEnd(b, colr);
    boxEnd(b, se);
    boxEnd(b, stsd);

    size_t stts = boxBegin(b, "stts");
    u32(b, 0); u32(b, 1); u32(b, n); u32(b, delta);
    boxEnd(b, stts);

    size_t stsc = boxBegin(b, "stsc");
    u32(b, 0); u32(b, 1); u32(b, 1); u32(b, 1); u32(b, 1);   // 1 frame por chunk
    boxEnd(b, stsc);

    size_t stsz = boxBegin(b, "stsz");
    u32(b, 0); u32(b, 0); u32(b, n);
    for (uint32_t s : sizes) u32(b, s);
    boxEnd(b, stsz);

    size_t co = boxBegin(b, need64 ? "co64" : "stco");
    u32(b, 0); u32(b, n);
    for (uint64_t o : offs) {
        if (need64) u64(b, o); else u32(b, (uint32_t)o);
    }
    boxEnd(b, co);

    boxEnd(b, stbl);
    boxEnd(b, minf);
    boxEnd(b, mdia);
    boxEnd(b, trak);

    size_t udta = boxBegin(b, "udta");
    size_t swr = boxBegin(b, "\xa9swr");
    u16(b, 12); u16(b, 0x55c4); str(b, "SmartEncoder", 12);
    boxEnd(b, swr);
    boxEnd(b, udta);

    boxEnd(b, moov);
    return b;
}

static bool writeAll(FILE *f, const void *p, size_t n)
{
    return n == 0 || fwrite(p, 1, n, f) == n;
}

// ---------------------------------------------------------------- main

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--check") == 0)
        return doCheck();

    if (argc < 7) {
        fprintf(stderr, "uso: se_notchlc <W> <H> <fpsN> <fpsD> <quality> <out.mov>\n");
        return 9;
    }
    const int W = atoi(argv[1]);
    const int H = atoi(argv[2]);
    const int fpsN = atoi(argv[3]);
    const int fpsD = atoi(argv[4]);
    // argv[5] = quality (reservado; NotchLC usa qualidade nativa)
    const char *out = argv[6];

    if (W <= 0 || H <= 0 || W > 65535 || H > 65535) {
        fprintf(stderr, "dimensoes invalidas\n");
        return 9;
    }

    // Timescale do .mov: fps reduzido e escalado ate >= 10000 (como o ffmpeg:
    // 30 fps -> 15360/512, 50 fps -> 12800/256, 29.97 -> 11988/400).
    uint64_t ts = fpsN > 0 ? (uint64_t)fpsN : 25, dl = fpsD > 0 ? (uint64_t)fpsD : 1;
    const uint64_t g = gcd64(ts, dl);
    ts /= g; dl /= g;
    while (ts < 10000) { ts *= 2; dl *= 2; }

    HMODULE mod = NULL;
    HIC hic = openCompress(&mod);
    if (!hic) {
        fprintf(stderr, "NotchLC: codec indisponivel (instalar plugin QuickTime/AVI da Notch)\n");
        return 1;
    }

    BITMAPINFOHEADER in = {};
    in.biSize = sizeof(in);
    in.biWidth = W;
    in.biHeight = H;              // positivo = bottom-up (o ffmpeg faz vflip)
    in.biPlanes = 1;
    in.biBitCount = 32;           // 32-bit; o codec NLC1 le como RGBA
    in.biCompression = BI_RGB;
    in.biSizeImage = (DWORD)W * H * 4;

    const LONG fsz0 = (LONG)ICCompressGetFormatSize(hic, &in);
    const bool sizeKnown = fsz0 >= (LONG)sizeof(BITMAPINFOHEADER);
    const DWORD osz = sizeKnown ? (DWORD)fsz0 : (DWORD)(sizeof(BITMAPINFOHEADER) + 2048);
    BITMAPINFOHEADER *ob = (BITMAPINFOHEADER *)calloc(1, osz);
    if (!ob || ICCompressGetFormat(hic, &in, ob) != ICERR_OK) {
        fprintf(stderr, "NotchLC: ICCompressGetFormat falhou\n");
        return 4;
    }
    // Extradata do formato (bytes depois do BITMAPINFOHEADER) -> atom 'glbl'.
    Buf extradata;
    if (sizeKnown && osz > sizeof(BITMAPINFOHEADER) && osz - sizeof(BITMAPINFOHEADER) <= 4096)
        extradata.assign((uint8_t *)ob + sizeof(BITMAPINFOHEADER), (uint8_t *)ob + osz);

    const DWORD maxc = ICCompressGetSize(hic, &in, ob);
    if (ICCompressBegin(hic, &in, ob) != ICERR_OK) {
        fprintf(stderr, "NotchLC: ICCompressBegin falhou\n");
        return 5;
    }

    FILE *f = fopen(out, "wb+");
    if (!f) {
        fprintf(stderr, "NotchLC: nao foi possivel criar %s\n", out);
        return 6;
    }
    setvbuf(f, NULL, _IOFBF, 16 * 1024 * 1024);

    // ftyp + wide + mdat (o 'wide' reserva 8 bytes para o mdat passar a 64 bits).
    Buf head;
    size_t ftyp = boxBegin(head, "ftyp");
    tag(head, "qt  "); u32(head, 0x00000200); tag(head, "qt  ");
    boxEnd(head, ftyp);
    const uint64_t widePos = head.size();
    u32(head, 8); tag(head, "wide");
    u32(head, 0); tag(head, "mdat");             // tamanho corrigido no fim
    if (!writeAll(f, head.data(), head.size())) {
        fprintf(stderr, "NotchLC: erro de escrita (disco cheio?)\n");
        fclose(f);
        DeleteFileA(out);
        return 12;
    }
    const uint64_t dataStart = widePos + 16;

    BYTE *cbuf = (BYTE *)malloc(maxc ? maxc : (size_t)W * H * 4);
    const size_t frameBytes = (size_t)W * H * 4;
    BYTE *fr = (BYTE *)malloc(frameBytes);
    if (!cbuf || !fr) {
        fprintf(stderr, "NotchLC: sem memoria\n");
        fclose(f);
        DeleteFileA(out);
        return 11;
    }

    std::vector<uint64_t> offs;
    std::vector<uint32_t> sizes;
    uint64_t pos = dataStart;
    int rc = 0;

    _setmode(_fileno(stdin), _O_BINARY);
    for (int idx = 0;; idx++) {
        size_t got = 0;
        while (got < frameBytes) {
            size_t r = fread(fr + got, 1, frameBytes - got, stdin);
            if (r == 0)
                break;
            got += r;
        }
        if (got < frameBytes)
            break;   // EOF / frame incompleto

        DWORD ckid = 0, flags = 0;
        DWORD crc = ICCompress(hic, 0, ob, cbuf, &in, fr, &ckid, &flags, idx, 0, 0, NULL, NULL);
        if (crc != ICERR_OK) {
            fprintf(stderr, "NotchLC: ICCompress frame %d erro %ld\n", idx, (long)crc);
            rc = 5;
            break;
        }
        const uint32_t sz = (uint32_t)ob->biSizeImage;
        if (!writeAll(f, cbuf, sz)) {
            fprintf(stderr, "NotchLC: erro de escrita no frame %d (disco cheio?)\n", idx);
            rc = 12;
            break;
        }
        offs.push_back(pos);
        sizes.push_back(sz);
        pos += sz;
    }

    ICCompressEnd(hic);
    ICClose(hic);

    if (rc == 0 && sizes.empty())
        rc = 10;

    if (rc == 0) {
        // Corrigir o tamanho do mdat: 32 bits se couber; senao, o 'wide' + header
        // do mdat passam a um header de 64 bits (size=1 + largesize).
        const uint64_t mdatSize = 8 + (pos - dataStart);
        Buf fix;
        uint64_t fixPos;
        if (mdatSize <= 0xFFFFFFFFull) {
            fixPos = widePos + 8;
            u32(fix, (uint32_t)mdatSize);
        } else {
            fixPos = widePos;
            u32(fix, 1); tag(fix, "mdat"); u64(fix, mdatSize + 8);
        }
        const Buf moov = buildMoov(W, H, (uint32_t)ts, (uint32_t)dl, offs, sizes, extradata);
        if (_fseeki64(f, (long long)pos, SEEK_SET) != 0 ||
            !writeAll(f, moov.data(), moov.size()) ||
            _fseeki64(f, (long long)fixPos, SEEK_SET) != 0 ||
            !writeAll(f, fix.data(), fix.size()) ||
            fflush(f) != 0) {
            fprintf(stderr, "NotchLC: erro ao fechar o .mov (disco cheio?)\n");
            rc = 12;
        }
    }
    if (fclose(f) != 0 && rc == 0)
        rc = 12;
    if (rc != 0)
        DeleteFileA(out);   // nunca deixar um .mov partido para tras

    if (rc == 0)
        fprintf(stderr, "NotchLC: %u frames -> %s (%.2f GB)\n",
                (unsigned)sizes.size(), out, (double)pos / (1024.0 * 1024.0 * 1024.0));
    return rc;
}
