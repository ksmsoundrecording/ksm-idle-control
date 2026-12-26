# Builds everything and packs the installer:  out\KSM_Idle_Control_Setup.exe
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot; $out = Join-Path $here 'out'; New-Item -ItemType Directory -Force $out | Out-Null
& "$here\make_assets.ps1" | Out-Null
& "$here\build_plugin.ps1" -Test
$manifest = Join-Path $out 'setup.manifest'
@"
<?xml version="1.0" encoding="utf-8"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity version="1.0.0.0" name="KSM.IdleControl.Setup"/>
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v2"><security><requestedPrivileges xmlns="urn:schemas-microsoft-com:asm.v3"><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility>
</assembly>
"@ | Set-Content $manifest -Encoding utf8
$name = 'KSM_Idle_Control_Setup.exe'
$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
& $csc /nologo /target:winexe /optimize+ /codepage:65001 /out:"$out\$name" /win32icon:"$here\assets\idle.ico" /win32manifest:"$manifest" `
    /resource:"$out\ksm_idle_control.dll,plugin.dll" /resource:"$here\assets\logo.png,logo.png" /resource:"$here\assets\idle.ico,idle.ico" /resource:"$here\README.txt,README.txt" `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll "$here\KSMSetup.cs"
if ($LASTEXITCODE -ne 0) { throw 'Installer build failed' }
Get-Item "$out\$name" | Select-Object Name, Length
