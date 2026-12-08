@echo off
REM Build do Smart Encoder (C++/Qt) - replica a toolchain do Smart Player.
call H:\Tools\msvc\setup_x64.bat
set PY=C:\Users\smartvideodesktop01\AppData\Roaming\python\Python312
set CM="%PY%\site-packages\cmake\data\bin\cmake.exe"
set NJ="%PY%\Scripts\ninja.exe"

%CM% -S "H:\Smart Encoder" -B "H:\Smart Encoder\build" -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_MAKE_PROGRAM=%NJ% ^
  -DCMAKE_PREFIX_PATH=H:/Tools/Qt/6.8.3/msvc2022_64
if errorlevel 1 ( echo === CONFIG_FAILED === & exit /b 1 )

%NJ% -C "H:\Smart Encoder\build"
echo === BUILD_EXIT=%errorlevel% ===
