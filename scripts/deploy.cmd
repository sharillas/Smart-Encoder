@echo off
REM Deploy do Smart Encoder: build + windeployqt + FFmpeg -> dist\SmartEncoder
setlocal
set QTDIR=H:\Tools\Qt\6.8.3\msvc2022_64
set ROOT=H:\Smart Encoder
set APP=%ROOT%\dist\SmartEncoder
set FFSRC=H:\Smart-Player\third_party\ffmpeg\bin

call "%ROOT%\scripts\build.cmd"

echo === a preparar pasta dist ===
if exist "%APP%" rmdir /S /Q "%APP%"
mkdir "%APP%"
copy /Y "%ROOT%\build\SmartEncoder.exe" "%APP%\" >nul
copy /Y "%ROOT%\build\se_notchlc.exe" "%APP%\" >nul

echo === windeployqt ===
"%QTDIR%\bin\windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw --compiler-runtime "%APP%\SmartEncoder.exe"

echo === FFmpeg embutido ===
mkdir "%APP%\ffmpeg\bin"
xcopy /Y /E "%FFSRC%\*" "%APP%\ffmpeg\bin\" >nul

echo === yt-dlp embutido ===
mkdir "%APP%\yt-dlp"
copy /Y "%ROOT%\third_party\yt-dlp\yt-dlp.exe" "%APP%\yt-dlp\" >nul
REM Deno (runtime JS que o yt-dlp usa para os desafios do YouTube; MIT)
if exist "%ROOT%\third_party\yt-dlp\deno.exe" copy /Y "%ROOT%\third_party\yt-dlp\deno.exe" "%APP%\yt-dlp\" >nul
if exist "%ROOT%\third_party\yt-dlp\LICENSE-deno.md" copy /Y "%ROOT%\third_party\yt-dlp\LICENSE-deno.md" "%APP%\yt-dlp\" >nul

echo === vtracer embutido (PNG/JPEG -^> SVG) ===
mkdir "%APP%\vtracer"
copy /Y "%ROOT%\third_party\vtracer\vtracer.exe" "%APP%\vtracer\" >nul

echo === libmpv (separador PLAYER) ===
REM libmpv LGPL compilada do fork sharillas/mpv (ver scripts\build_libmpv.md) +
REM dependencias + licencas, numa subpasta mpv\ (nao se mistura com as DLLs do Qt).
REM Sem ela o PLAYER mostra "indisponivel".
if exist "%ROOT%\third_party\mpv\dist\libmpv-2.dll" (
    mkdir "%APP%\mpv"
    xcopy /Y /E /Q "%ROOT%\third_party\mpv\dist\*" "%APP%\mpv\" >nul
    echo libmpv incluido
) else (
    echo libmpv NAO incluido
)

echo === DEPLOY_DONE: %APP% ===
dir /B "%APP%"
endlocal
