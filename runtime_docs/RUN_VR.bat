@echo off
setlocal
cd /d "%~dp0"
set "VK_LOADER_LAYERS_DISABLE=~all~"
set "VK_LAYER_UNIQUE_HANDLES="
"%~dp0boxplorer2_vulkan.exe" --unified-interactive --dlss-mode quality --dlss-preset k --scene rrrola
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
  echo Boxplorer2 exited with code %RC%.
  pause
)
exit /b %RC%
