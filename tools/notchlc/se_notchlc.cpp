// =====================================================================
// se_notchlc.exe  -  Encoder nativo NotchLC (Smart Encoder)
//
// Usa o codec VfW "VIDC.NLC1" (NotchLCCodec.dll) via ICCompress para
// escrever um AVI NotchLC. O Smart Encoder alimenta frames RGBA
// (bottom-up) pelo stdin; depois o ffmpeg faz remux -c copy para .mov.
// (O DIB e 32-bit BI_RGB mas o codec NLC1 le os bytes como RGBA.)
// Nao depende do Adobe nem de licenca Notch (APT).
//
//   se_notchlc.exe --check
//       -> 0 se o codec NotchLC abre para compressao; !=0 caso contrario.
//
//   se_notchlc.exe <W> <H> <fpsN> <fpsD> <quality> <out.avi>
//       -> le frames RGBA (W*H*4, bottom-up) do stdin, codifica NotchLC,
//          escreve <out.avi>. (quality e reservado; o NotchLC usa a sua
//          qualidade nativa constante.)
// =====================================================================
#include <windows.h>
#include <vfw.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <io.h>
#include <fcntl.h>
#pragma comment(lib, "vfw32.lib")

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

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--check") == 0)
        return doCheck();

    if (argc < 7) {
        fprintf(stderr, "uso: se_notchlc <W> <H> <fpsN> <fpsD> <quality> <out.avi>\n");
        return 9;
    }
    const int W = atoi(argv[1]);
    const int H = atoi(argv[2]);
    const int fpsN = atoi(argv[3]);
    const int fpsD = atoi(argv[4]);
    // argv[5] = quality (reservado; NotchLC usa qualidade nativa)
    const char *out = argv[6];

    if (W <= 0 || H <= 0) {
        fprintf(stderr, "dimensoes invalidas\n");
        return 9;
    }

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

    DWORD osz = ICCompressGetFormatSize(hic, &in);
    if ((LONG)osz < (LONG)sizeof(BITMAPINFOHEADER))
        osz = sizeof(BITMAPINFOHEADER) + 2048;
    BITMAPINFOHEADER *ob = (BITMAPINFOHEADER *)calloc(1, osz);
    if (!ob || ICCompressGetFormat(hic, &in, ob) != ICERR_OK) {
        fprintf(stderr, "NotchLC: ICCompressGetFormat falhou\n");
        return 4;
    }
    const DWORD maxc = ICCompressGetSize(hic, &in, ob);
    if (ICCompressBegin(hic, &in, ob) != ICERR_OK) {
        fprintf(stderr, "NotchLC: ICCompressBegin falhou\n");
        return 5;
    }

    AVIFileInit();
    PAVIFILE pf = NULL;
    DeleteFileA(out);
    if (AVIFileOpenA(&pf, out, OF_WRITE | OF_CREATE, NULL) != 0) {
        fprintf(stderr, "NotchLC: AVIFileOpen falhou (%s)\n", out);
        return 6;
    }
    AVISTREAMINFOA si = {};
    si.fccType = streamtypeVIDEO;
    si.fccHandler = ob->biCompression ? ob->biCompression : mmioFOURCC('N', 'L', 'C', '1');
    si.dwScale = fpsD > 0 ? fpsD : 1;
    si.dwRate = fpsN > 0 ? fpsN : 25;
    si.rcFrame.right = W;
    si.rcFrame.bottom = H;
    si.dwSuggestedBufferSize = maxc;
    PAVISTREAM ps = NULL;
    if (AVIFileCreateStreamA(pf, &ps, &si) != 0) {
        fprintf(stderr, "NotchLC: AVIFileCreateStream falhou\n");
        return 7;
    }
    if (AVIStreamSetFormat(ps, 0, ob, osz) != 0) {
        fprintf(stderr, "NotchLC: AVIStreamSetFormat falhou\n");
        return 8;
    }

    BYTE *cbuf = (BYTE *)malloc(maxc ? maxc : (size_t)W * H * 4);
    const size_t fsz = (size_t)W * H * 4;
    BYTE *fr = (BYTE *)malloc(fsz);
    if (!cbuf || !fr) {
        fprintf(stderr, "NotchLC: sem memoria\n");
        return 11;
    }

    _setmode(_fileno(stdin), _O_BINARY);
    int idx = 0;
    for (;;) {
        size_t got = 0;
        while (got < fsz) {
            size_t r = fread(fr + got, 1, fsz - got, stdin);
            if (r == 0)
                break;
            got += r;
        }
        if (got < fsz)
            break;   // EOF / frame incompleto

        DWORD ckid = 0, flags = 0;
        DWORD rc = ICCompress(hic, 0, ob, cbuf, &in, fr, &ckid, &flags, idx, 0, 0, NULL, NULL);
        if (rc != ICERR_OK) {
            fprintf(stderr, "NotchLC: ICCompress frame %d erro %ld\n", idx, (long)rc);
            break;
        }
        AVIStreamWrite(ps, idx, 1, cbuf, (LONG)ob->biSizeImage,
                       (flags & AVIIF_KEYFRAME) ? AVIIF_KEYFRAME : 0, NULL, NULL);
        idx++;
    }

    ICCompressEnd(hic);
    AVIStreamRelease(ps);
    AVIFileRelease(pf);
    AVIFileExit();
    ICClose(hic);

    fprintf(stderr, "NotchLC: %d frames -> %s\n", idx, out);
    return idx > 0 ? 0 : 10;
}
