param([ValidateSet('314','316')][string]$Provider='314',[switch]$Unified,[string]$NgxRoot='', [string]$DlssDll='')
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'release_paths.ps1')
$root = Get-BoxplorerRoot
$xr = Get-OpenXrSdkRoot
$legacy=$Provider -eq '314'
$source=Join-Path $root 'source'
$build=Join-Path $root "build-vulkan-fsr$Provider-probe"
if($Unified){if(!$legacy){throw 'Unified requires FSR 3.1.4'};$build=Join-Path $root 'build-vulkan-unified'}
$release=Join-Path $build 'Release'
$loader=Join-Path $xr 'build64\src\loader\Release\openxr_loader.lib'
if($legacy){
 $sdk = Get-FidelityFxRoot '1.1.4'
 $bin=Join-Path $sdk 'PrebuiltSignedDLL'
 $required=@((Join-Path $sdk 'ffx-api\include\ffx_api\vk\ffx_api_vk.h'),(Join-Path $sdk 'ffx-api\include\ffx_api\ffx_upscale.h'),(Join-Path $bin 'amd_fidelityfx_vk.lib'),(Join-Path $bin 'amd_fidelityfx_vk.dll'))
 $dlls=@('amd_fidelityfx_vk.dll'); $legacyFlag='ON'
}else{
 $sdk = Get-FidelityFxRoot '2.4.0'
 $kit=Join-Path $sdk 'Kits\FidelityFX'; $bin=Join-Path $kit 'signedbin'
 $required=@((Join-Path $kit 'api\include\vk\ffx_api_vk.h'),(Join-Path $kit 'upscalers\include\ffx_upscale.h'),(Join-Path $bin 'amd_fidelityfx_loader_vk.lib'),(Join-Path $bin 'amd_fidelityfx_loader_vk.dll'),(Join-Path $bin 'amd_fidelityfx_upscaler_vk.dll'))
 $dlls=@('amd_fidelityfx_loader_vk.dll','amd_fidelityfx_upscaler_vk.dll'); $legacyFlag='OFF'
}
$required+=@($loader,(Join-Path $xr 'include\openxr\openxr.h'))
foreach($path in $required){if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw "Missing file: $path. See README.md for SDK paths and setup."}}
if($legacy){
 $expected='A1624CC4238FEF046F30C4D80CE3F47BE63FC5F5373F49E3EE9EDB9960F54C78'
 $actual=(Get-FileHash -LiteralPath (Join-Path $bin 'amd_fidelityfx_vk.dll') -Algorithm SHA256).Hash
 if($actual -ne $expected){throw "Unrecognized SDK 1.1.4 Vulkan DLL: $actual. This probe only patches the audited DLL."}
}
if($Unified){
$caches=@(Get-BoxplorerPreviousBuilds | Where-Object {($_.Name -like 'build-vulkan*ngx*' -or $_.Name -like 'build-vulkan*unified*') -and $_.FullName -ne $build} | Sort-Object LastWriteTime -Descending)
foreach($dir in $caches){
 $cache=Join-Path $dir.FullName 'CMakeCache.txt';if(!(Test-Path -LiteralPath $cache)){continue}
 $content=Get-Content -LiteralPath $cache
 if(!$NgxRoot){$line=$content | Where-Object {$_ -match '^BOXPLORER_NGX_ROOT:[^=]+='} | Select-Object -First 1;if($line){$candidate=($line -split '=',2)[1];if($candidate -and (Test-Path -LiteralPath (Join-Path $candidate 'include\nvsdk_ngx_vk.h'))){$NgxRoot=$candidate}}}
 if(!$DlssDll){$line=$content | Where-Object {$_ -match '^BOXPLORER_DLSS_RUNTIME:[^=]+='} | Select-Object -First 1;if($line){$candidate=($line -split '=',2)[1];if($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)){$DlssDll=$candidate}};if(!$DlssDll){$candidate=Join-Path $dir.FullName 'Release\nvngx_dlss.dll';if(Test-Path -LiteralPath $candidate -PathType Leaf){$DlssDll=$candidate}}}
}
if(!$NgxRoot){$NgxRoot=(Read-Host 'NGX SDK directory (Streamline external/ngx-sdk)').Trim('"')}
if(!$DlssDll){$DlssDll=(Read-Host 'Full path to existing nvngx_dlss.dll').Trim('"')}
if(!$NgxRoot -or !$DlssDll){throw 'NGX SDK and official DLSS DLL required.'}
foreach($path in @((Join-Path $NgxRoot 'lib\Windows_x86_64\nvsdk_ngx_d.lib'),(Join-Path $NgxRoot 'include\nvsdk_ngx_vk.h'),$DlssDll,$loader)){if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw "Missing: $path"}}
}
if(Get-Process -Name 'boxplorer2_vulkan' -ErrorAction SilentlyContinue){throw 'Close boxplorer2_vulkan.exe before building.'}
New-Item -ItemType Directory -Path $root -Force | Out-Null
& python.exe (Join-Path $PSScriptRoot 'install_v124.py') $root
if($LASTEXITCODE -ne 0){throw 'Source installation failed.'}
& cmake -S $source -B $build -A x64 -DBOXPLORER_RRROLA_ONLY=OFF "-DOPENXR_INCLUDE_DIR=$xr\include" "-DOPENXR_LOADER_LIBRARY=$loader" "-DBOXPLORER_FSR3_ROOT=$sdk" "-DBOXPLORER_FSR3_LEGACY=$legacyFlag" "-DBOXPLORER_NGX_ROOT=$NgxRoot" "-DBOXPLORER_DLSS_RUNTIME=$DlssDll"
if($LASTEXITCODE -ne 0){throw 'CMake configuration failed.'}
& cmake --build $build --config Release --parallel
if($LASTEXITCODE -ne 0){throw 'Build failed.'}
$xrDll=Join-Path (Split-Path $loader) 'openxr_loader.dll'
if(!(Test-Path -LiteralPath $xrDll -PathType Leaf)){
 foreach($dir in @(Get-BoxplorerPreviousBuilds)){
  $candidate=Join-Path $dir.FullName 'Release\openxr_loader.dll'
  if(Test-Path -LiteralPath $candidate -PathType Leaf){$xrDll=$candidate;break}
 }
}
if((!(Test-Path -LiteralPath $xrDll)) -and ${env:ProgramFiles(x86)}){$xrDll=Join-Path ${env:ProgramFiles(x86)} 'Steam\steamapps\common\SteamVR\bin\win64\openxr_loader.dll'}
if(Test-Path -LiteralPath $xrDll -PathType Leaf){Write-Host "OpenXR loader: $xrDll";Copy-Item -LiteralPath $xrDll -Destination $release -Force}else{throw 'OpenXR loader DLL not found (SDK, earlier builds, default SteamVR).'}
foreach($name in $dlls){Copy-Item -LiteralPath (Join-Path $bin $name) -Destination $release -Force}
foreach($name in @('amd_fidelityfx_vk.dll','amd_fidelityfx_loader_vk.dll','amd_fidelityfx_upscaler_vk.dll')){
 if($name -notin $dlls -and (Test-Path -LiteralPath (Join-Path $release $name))){throw "Mixed FidelityFX DLLs in $release. Remove unexpected $name and rebuild."}
}
if($Unified){Copy-Item -LiteralPath $DlssDll -Destination (Join-Path $release 'nvngx_dlss.dll') -Force}
Write-Host "V1.06 FSR $Provider probe ready: $release"
