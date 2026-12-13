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

echo === vtracer embutido (PNG/JPEG -^> SVG) ===
mkdir "%APP%\vtracer"
copy /Y "%ROOT%\third_party\vtracer\vtracer.exe" "%APP%\vtracer\" >nul

echo === libmpv (separador PLAYER) ===
REM So e incluido se existir em third_party\mpv (sem ele o PLAYER mostra "indisponivel").
if exist "%ROOT%\third_party\mpv\libmpv-2.dll" (
    copy /Y "%ROOT%\third_party\mpv\libmpv-2.dll" "%APP%\" >nul
    if exist "%ROOT%\third_party\mpv\LICENSE-mpv.txt" copy /Y "%ROOT%\third_party\mpv\LICENSE-mpv.txt" "%APP%\" >nul
    echo libmpv incluido
) else (
    echo libmpv NAO incluido
)

echo === DEPLOY_DONE: %APP% ===
dir /B "%APP%"
endlocal
