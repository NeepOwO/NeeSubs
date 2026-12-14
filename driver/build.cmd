@echo off
setlocal
cd /d "%~dp0.."
set "wdk=%CD%\.deps\wdk\c"
set "kit=10.0.26100.0"
if not exist "%wdk%\Include\%kit%\km\ntddk.h" (
  if not exist .deps\wdk mkdir .deps\wdk
  curl.exe -fsSL https://api.nuget.org/v3-flatcontainer/microsoft.windows.wdk.x64/10.0.26100.6584/microsoft.windows.wdk.x64.10.0.26100.6584.nupkg -o .deps\wdk.zip || exit /b 1
  powershell.exe -NoProfile -Command "if ((Get-FileHash .deps\wdk.zip).Hash -ne 'C393D03DFB640B5C92F546B32F6770EF68CD3AAF691956E7D66D8E2C28A1B55E') {exit 1}" || exit /b 1
  tar -xf .deps\wdk.zip -C .deps\wdk || exit /b 1
)
if not defined VCToolsInstallDir (
  for /f "tokens=*" %%i in ('"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
)
if not exist build_driver mkdir build_driver
cd build_driver
set "src=..\driver\Source"
set "km=%wdk%\Include\%kit%\km"
cl /nologo /c /kernel /Zi /O2 /GS /GR- /Zl /W3 /D_NEW_DELETE_OPERATORS_ /DPC_IMPLEMENTATION /D_AMD64_ /DAMD64 /D_WIN64 /D_WIN32_WINNT=0x0A00 /DNTDDI_VERSION=0x0A00000C /I"%wdk%\Include\wdf\kmdf\1.33" /DUNICODE /D_UNICODE /I"%km%" /I"%km%\crt" /I"%wdk%\Include\%kit%\shared" /I%src%\Inc /I%src%\Main /I%src%\Utilities /I%src%\Filters %src%\Main\*.cpp %src%\Utilities\*.cpp %src%\Filters\*.cpp || exit /b 1
link /nologo /driver /debug:full /opt:ref /pdbaltpath:SimpleAudioSample.pdb /subsystem:native /entry:FxDriverEntry /libpath:"%wdk%\Lib\wdf\kmdf\x64\1.33" WdfDriverEntry.lib WdfLdr.lib /nodefaultlib /out:SimpleAudioSample.sys /libpath:"%wdk%\Lib\%kit%\km\x64" adapter.obj basetopo.obj common.obj mintopo.obj minwavert.obj minwavertstream.obj NewDelete.obj hw.obj kshelper.obj savedata.obj ToneGenerator.obj micarraytopo.obj speakertopo.obj ntoskrnl.lib hal.lib portcls.lib stdunk.lib libcntpr.lib BufferOverflowFastFailK.lib wmilib.lib ks.lib || exit /b 1
copy /y %src%\Main\SimpleAudioSample.inx SimpleAudioSample.inf
"%wdk%\bin\%kit%\x64\stampinf.exe" -f SimpleAudioSample.inf -a amd64 -k 1.33 -d "*" -v 0.2.0.0 || exit /b 1
"%wdk%\bin\%kit%\x86\Inf2Cat.exe" /driver:. /os:10_GE_X64 /uselocaltime || exit /b 1
makecab.exe /F ..\driver\submission.ddf || exit /b 1
cl /nologo /O2 /MT /EHsc /DUNICODE /D_UNICODE ..\driver\register.cpp setupapi.lib newdev.lib /Fe:register.exe
