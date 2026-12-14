@echo off
setlocal
cd /d "%~dp0"
set "RESULTS=Diagnostics\run-%RANDOM%-%RANDOM%"
mkdir "%RESULTS%" || exit /b 1
set "LOG=%RESULTS%\benchmark.txt"
echo Frog Engine - Offline Vulkan checks > "%LOG%"
echo Rendering the globe and terrain at 1920 x 1080...
frog.exe --offline --view 5 --size 1920x1080 --still "%RESULTS%\Earth.png" >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 1 --size 1920x1080 --clean --still "%RESULTS%\Eiger.png" >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 7 --time 54 --size 1920x1080 --still "%RESULTS%\Italy.png" >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 9 --time 5 --size 1920x1080 --still "%RESULTS%\Fuji.png" >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 0 --time 34 --size 1920x1080 --clean --still "%RESULTS%\City.png" >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 0 --time 113 --size 1920x1080 --clean --still "%RESULTS%\Bridge.png" >> "%LOG%" 2>&1 || goto failed
echo Measuring downtown, the Alpine descent and the cross-border route...
frog.exe --offline --view 0 --time 27 --clean --size 1920x1080 --bench 1200 >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 6 --clean --size 1920x1080 --bench 1920 >> "%LOG%" 2>&1 || goto failed
frog.exe --offline --view 7 --clean --size 1920x1080 --bench 5040 >> "%LOG%" 2>&1 || goto failed
echo Running 600 frames of the windowed viewer...
frog.exe --offline --view 0 --time 105 --size 1440x900 --frames 600 >> "%LOG%" 2>&1 || goto failed
echo Done. Images and timings are in "%RESULTS%".
type "%LOG%"
pause
exit /b 0
:failed
type "%LOG%"
echo A check failed. See "%LOG%" and verify the current GPU driver supports Vulkan 1.3.
pause
exit /b 1
