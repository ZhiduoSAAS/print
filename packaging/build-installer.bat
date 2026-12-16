@echo off
setlocal
cd /d "%~dp0.."

rem Installer is always built with the release channel (saas.zhiduo.net.cn),
rem separate from the local dev test build in build64.
rem CERT_DOMAIN / CERT_QUERY_KEY are read by CMake from the environment.

set "BUILD_DIR=build-release"
set "MAKENSIS=C:\Program Files (x86)\NSIS\makensis.exe"
set "VCVARS=D:\VSBuildTools\VC\Auxiliary\Build\vcvars64.bat"
set "NINJA=D:\VSBuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
set "QTDIR=D:\Qt\5.15.2\msvc2019_64"
set "OPENSSL_ROOT=D:\Program Files (x86)\Miniconda3\Library"

if not exist "%VCVARS%" (
    echo [ERROR] MSVC environment not found: "%VCVARS%"
    exit /b 1
)
if not exist "%MAKENSIS%" (
    echo [ERROR] NSIS not found: "%MAKENSIS%"
    exit /b 1
)

call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

echo [1/5] configure release channel...
cmake -S . -B "%BUILD_DIR%" -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_PREFIX_PATH="%QTDIR%" ^
    -DCMAKE_MAKE_PROGRAM="%NINJA%" ^
    -DOPENSSL_ROOT_DIR="%OPENSSL_ROOT%" ^
    -DZHIDUO_BUILD_CHANNEL=release ^
    -DZHIDUO_BUILD_TESTS=OFF
if errorlevel 1 exit /b 1

echo [2/5] build...
cmake --build "%BUILD_DIR%"
if errorlevel 1 exit /b 1

echo [3/5] deploy runtime...
python tools\deploy.py "%BUILD_DIR%"
if errorlevel 1 exit /b 1

if "%CERT_QUERY_KEY%"=="" (
    echo [WARN] CERT_QUERY_KEY is not set; installer has no cert query key.
    echo        Run "set CERT_DOMAIN=..." and "set CERT_QUERY_KEY=..." before packaging.
)

echo [4/5] stage runtime files...
if exist dist\staging rmdir /s /q dist\staging
mkdir dist\staging
copy /y "%BUILD_DIR%\ZhiDuoPrintClient.exe" dist\staging\ >nul
copy /y "%BUILD_DIR%\ZhiDuoPrintClient.exe.manifest" dist\staging\ >nul
copy /y "%BUILD_DIR%\ZhiDuoUpdater.exe" dist\staging\ >nul
copy /y "%BUILD_DIR%\config.env" dist\staging\ >nul
copy /y "%BUILD_DIR%\Qt5*.dll" dist\staging\ >nul
copy /y "%BUILD_DIR%\lib*.dll" dist\staging\ >nul
copy /y "%BUILD_DIR%\msvcp*.dll" dist\staging\ >nul
copy /y "%BUILD_DIR%\vcruntime*.dll" dist\staging\ >nul
copy /y "%BUILD_DIR%\concrt140.dll" dist\staging\ >nul
copy /y "%BUILD_DIR%\vccorlib140.dll" dist\staging\ >nul
xcopy /e /i /y "%BUILD_DIR%\platforms" dist\staging\platforms >nul
xcopy /e /i /y "%BUILD_DIR%\imageformats" dist\staging\imageformats >nul
xcopy /e /i /y "%BUILD_DIR%\printsupport" dist\staging\printsupport >nul
xcopy /e /i /y "%BUILD_DIR%\styles" dist\staging\styles >nul
xcopy /e /i /y "%BUILD_DIR%\bearer" dist\staging\bearer >nul
xcopy /e /i /y "%BUILD_DIR%\iconengines" dist\staging\iconengines >nul

echo [5/5] build installer...
"%MAKENSIS%" /INPUTCHARSET UTF8 packaging\zhiduo-print-client.nsi
if errorlevel 1 exit /b 1

echo DONE: dist installer (release/saas)
