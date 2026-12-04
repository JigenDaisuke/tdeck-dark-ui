@echo off
setlocal
title TDeck Dark UI - preparazione sorgenti
echo.
echo  ==========================================================
echo   TDeck Dark UI - preparazione dei sorgenti per la build
echo  ==========================================================
echo.

where git >nul 2>&1
if errorlevel 1 (
  echo  [ERRORE] Git non e' installato.
  echo  Installa "Git for Windows" da https://git-scm.com/download/win
  echo  con le opzioni predefinite, poi rilancia questo file.
  echo.
  pause
  exit /b 1
)

set "BASE=C:\meshtastic"
if not exist "%BASE%" mkdir "%BASE%"
cd /d "%BASE%" || goto err

git config --global core.longpaths true

echo  [1/4] Scarico TDeck Dark UI (patch)...
if exist "tdeck-dark-ui\.git" (
  git -C tdeck-dark-ui pull --ff-only || goto err
) else (
  git clone https://github.com/JigenDaisuke/tdeck-dark-ui.git || goto err
)

echo.
echo  [2/4] Scarico il firmware Meshtastic (qualche minuto)...
if not exist "firmware\.git" (
  git clone https://github.com/meshtastic/firmware.git || goto err
)
cd firmware || goto err
git am --abort >nul 2>&1
git checkout -f -B mtdark 0ec0660559f9d74762f78e1c9e9b9a8b5436cfda || goto err
git submodule update --init || goto err
git -c user.name="TDeck Dark UI" -c user.email=tdeck@localhost am "%BASE%\tdeck-dark-ui\patches\firmware.patch" || goto err
cd /d "%BASE%"

echo.
echo  [3/4] Scarico device-ui...
if not exist "device-ui\.git" (
  git clone https://github.com/meshtastic/device-ui.git || goto err
)
cd device-ui || goto err
git am --abort >nul 2>&1
git checkout -f -B mtdark 38cd6a53027349948781767ea0e0aa8bf5079b2f || goto err
git -c user.name="TDeck Dark UI" -c user.email=tdeck@localhost am "%BASE%\tdeck-dark-ui\patches\device-ui.patch" || goto err
cd /d "%BASE%"

echo.
echo  [4/4] Fatto!
echo.
echo  Ora apri Visual Studio Code, File - Apri cartella - %BASE%\firmware
echo  e compila l'ambiente "t-deck-mtdark".
echo.
pause
exit /b 0

:err
echo.
echo  [ERRORE] Qualcosa e' andato storto: copia le righe qui sopra e inviale a Claude.
echo.
pause
exit /b 1
