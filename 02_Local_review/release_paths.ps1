# V1.06 uses a dedicated folder; earlier builds are read-only SDK discovery sources.
function Get-BoxplorerRoot {
    if ($env:BOXPLORER2_ROOT) {
        $requested=[IO.Path]::GetFullPath($env:BOXPLORER2_ROOT).TrimEnd('\')
        if($requested -ine 'D:\boxplorer2' -and !$requested.StartsWith('D:\boxplorer2\',[StringComparison]::OrdinalIgnoreCase)){return $requested}
        Write-Warning 'Ignoring legacy BOXPLORER2_ROOT: V1.06 must remain separate from D:\boxplorer2.'
    }
    if ([IO.Directory]::Exists('D:\')) { return 'D:\Boxplorer2_openXR_v1.06' }
    return $PSScriptRoot
}
function Get-BoxplorerPreviousBuilds {
    $dirs=@()
    foreach($base in @((Get-BoxplorerRoot),'D:\Boxplorer2_openXR_v1.06','D:\Boxplorer2_openXR_v1.05','D:\Boxplorer2_openXR_v1.04','D:\Boxplorer2_openXR_v1.03','D:\Boxplorer2_openXR_v1.02','D:\Boxplorer2_openXR_v1.01','D:\boxplorer2')){
        if(Test-Path -LiteralPath $base -PathType Container){
            $dirs+=@(Get-ChildItem -LiteralPath $base -Directory -ErrorAction SilentlyContinue | Where-Object {$_.Name -like 'build-vulkan*'})
        }
    }
    $dirs | Sort-Object LastWriteTime -Descending
}
function Get-OpenXrSdkRoot {
    if ($env:BOXPLORER2_OPENXR_SDK) { return [IO.Path]::GetFullPath($env:BOXPLORER2_OPENXR_SDK) }
    return 'D:\OpenXR-SDK-Source-release-1.1.65'
}
function Get-FidelityFxRoot([string]$Version) {
    if ($env:BOXPLORER2_FFX_SDK) { return [IO.Path]::GetFullPath($env:BOXPLORER2_FFX_SDK) }
    $name = "FidelityFX-SDK-$Version"
    foreach ($drive in @('D:\','F:\')) {
        $path = [IO.Path]::Combine($drive,$name)
        if ([IO.Directory]::Exists($path)) { return $path }
    }
    return (Join-Path $PSScriptRoot $name)
}
