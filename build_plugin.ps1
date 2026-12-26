# Builds out\ksm_idle_control.dll.   -Test also builds and runs the offline tests.
#   -Sdk       include folder of the SCS SDK (default: %SCS_SDK%\include, else Downloads\scs_sdk_1_14\include)
#   -GameHome  the game's -homedir, only if you use one (for the test that reads your own controls.sii)
param([switch]$Test, [string]$Sdk, [string]$GameHome)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
if (-not $Sdk) { $Sdk = if ($env:SCS_SDK) { "$env:SCS_SDK\include" } else { "$env:USERPROFILE\Downloads\scs_sdk_1_14\include" } }
if (-not (Test-Path "$Sdk\scssdk_input.h")) { throw "SCS SDK not found in $Sdk (use -Sdk or set SCS_SDK)" }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio with the C++ tools was not found' }
$vcvars = "$vs\VC\Auxiliary\Build\vcvars64.bat"
$out = Join-Path $here 'out'; $obj = Join-Path $here 'obj'; New-Item -ItemType Directory -Force $out, $obj | Out-Null
$libs = 'dinput8.lib dxguid.lib ole32.lib user32.lib shell32.lib xinput9_1_0.lib'
cmd /c "`"$vcvars`" >nul 2>&1 && cl /nologo /O2 /MT /LD /EHsc /W3 /utf-8 /I`"$sdk`" /Fo`"$obj\\`" /Fe`"$out\ksm_idle_control.dll`" `"$here\ksm_idle_control.cpp`" /link /DLL $libs"
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
Write-Host "Built: $out\ksm_idle_control.dll"
if ($Test) {
    cmd /c "`"$vcvars`" >nul 2>&1 && cl /nologo /O2 /MT /EHsc /W3 /utf-8 /I`"$sdk`" /Fo`"$obj\\`" /Fe`"$obj\test.exe`" `"$here\test\test.cpp`" /link $libs"
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    Push-Location $obj
    try { $run = if ($GameHome) { @('-homedir', $GameHome) } else { @() }; & "$obj\test.exe" @run; if ($LASTEXITCODE -ne 0) { throw 'Tests failed' } } finally { Pop-Location }
}
