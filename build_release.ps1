# Build the original V1.06 unified Release, then copy only runtime assets.
param([string]$NgxRoot='', [string]$DlssDll='')
$ErrorActionPreference='Stop'
$destination='D:\boxplorer2_openxr_v1.06'
if(!(Test-Path -LiteralPath 'D:\' -PathType Container)){throw 'D: drive not found.'}
$folder=[IO.Path]::GetFullPath($PSScriptRoot).TrimEnd('\')
if($folder -ieq $destination -or $folder.StartsWith($destination+'\',[StringComparison]::OrdinalIgnoreCase)){
    throw 'Extract the BUILD package outside the final release directory (e.g. D:\boxplorer2_release_builder), then run BUILD_RELEASE.bat.'
}
if(Get-Process -Name 'boxplorer2_vulkan' -ErrorAction SilentlyContinue){throw 'Close Boxplorer2 before building.'}
$work=Join-Path 'D:\' ('.boxplorer2_v106_build_'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$previous=[Environment]::GetEnvironmentVariable('BOXPLORER2_ROOT','Process')
$ok=$false
try {
    $env:BOXPLORER2_ROOT=$work
    Write-Host "Building Windows x64 Release in temporary workspace: $work"
    $params=@{Unified=$true}
    if($NgxRoot){$params.NgxRoot=$NgxRoot}
    if($DlssDll){$params.DlssDll=$DlssDll}
    & (Join-Path $PSScriptRoot 'build_v124.ps1') @params
    if($LASTEXITCODE -ne 0){throw 'Compilation did not complete successfully.'}
    & python.exe (Join-Path $PSScriptRoot 'package_runtime.py') $work $destination
    if($LASTEXITCODE -ne 0){throw 'Runtime packaging failed. The old release has been preserved.'}
    $ok=$true
} finally {
    [Environment]::SetEnvironmentVariable('BOXPLORER2_ROOT',$previous,'Process')
    if($ok){
        # Remove only the new, uniquely named temporary workspace.
        Remove-Item -LiteralPath $work -Recurse -Force
        Write-Host "Clean distribution ready: $destination"
        Write-Host 'Launch RUN_VR.bat or RUN_DESKTOP.bat in that folder.'
    }else{
        Write-Warning "Build workspace retained for diagnosis: $work"
    }
}
