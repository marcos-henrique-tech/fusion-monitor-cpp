#Requires -Version 5.1
<#
.SYNOPSIS
  Compila o NyFusion Monitor em Release, empacota com windeployqt e gera o instalador Inno Setup.

.DESCRIPTION
  Um comando, a partir da raiz do repositório (ou de qualquer pasta):

    powershell -ExecutionPolicy Bypass -File packaging\windows\build-installer.ps1

  A saída fica em out\installer\ (pasta já ignorada pelo git). A pasta
  intermediária é out\deploy\windows-x64. O binário Release do CMake vai
  para bin\Release\ (também gitignored).

  Este script NÃO usa o preset de usuário "x64-release", que está como
  RelWithDebInfo. Ele configura um build dedicado em
  out\build\x64-release-dist com CMAKE_BUILD_TYPE=Release.

.PARAMETER QtPrefix
  Prefixo do Qt (padrão: C:\Qt\6.12.1\msvc2022_64).

.PARAMETER SkipBuild
  Só reempacota um binário Release já compilado em bin\Release.
#>
[CmdletBinding()]
param(
    [string]$QtPrefix = "C:\Qt\6.12.1\msvc2022_64",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

function Write-Step([string]$Message) {
    Write-Host ""
    Write-Host "==> $Message" -ForegroundColor Cyan
}

function Get-RepoRoot {
    $here = $PSScriptRoot
    if (-not $here) { $here = (Get-Location).Path }
    $root = (Resolve-Path (Join-Path $here "..\..")).Path
    if (-not (Test-Path (Join-Path $root "CMakeLists.txt"))) {
        throw "Não achei a raiz do repositório a partir de $here"
    }
    return $root
}

function Get-ProjectVersionInfo([string]$RepoRoot) {
    $cmake = Get-Content (Join-Path $RepoRoot "CMakeLists.txt") -Raw
    $m = [regex]::Match($cmake, 'project\s*\(\s*ny_fusion_monitor\s+VERSION\s+([0-9]+(?:\.[0-9]+)*)')
    if (-not $m.Success) { throw "Não foi possível ler project(VERSION) em CMakeLists.txt" }
    $pre = ""
    $pm = [regex]::Match($cmake, 'set\(\s*NY_VERSION_PRERELEASE\s+"([^"]*)"')
    if ($pm.Success) { $pre = $pm.Groups[1].Value }
    $numeric = $m.Groups[1].Value
    $display = if ($pre) { "$numeric $pre" } else { $numeric }
    $outputBase = if ($pre) {
        "NyFusionMonitor-$numeric-$($pre.ToLowerInvariant())-win64-setup"
    } else {
        "NyFusionMonitor-$numeric-win64-setup"
    }
    [pscustomobject]@{
        Numeric    = $numeric
        PreRelease = $pre
        Display    = $display
        OutputBase = $outputBase
    }
}
function Find-VcVars64 {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($vs) {
            $p = Join-Path $vs.Trim() "VC\Auxiliary\Build\vcvars64.bat"
            if (Test-Path $p) { return $p }
        }
    }
    $fallback = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
    if (Test-Path $fallback) { return $fallback }
    throw "vcvars64.bat não encontrado. Instale o MSVC (Desktop development with C++)"
}

function Find-CMake([string]$VcVars) {
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $vsRoot = Split-Path (Split-Path (Split-Path (Split-Path $VcVars)))
    $candidates = @(
        (Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"),
        "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "C:\Program Files\CMake\bin\cmake.exe"
    )
    foreach ($c in $candidates) { if (Test-Path $c) { return $c } }
    throw "cmake.exe não encontrado"
}

function Find-ISCC {
    $cmd = Get-Command iscc.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe")
    )
    foreach ($c in $candidates) { if (Test-Path $c) { return $c } }
    throw "ISCC.exe não encontrado. Instale o Inno Setup 6: winget install --id JRSoftware.InnoSetup --scope user"
}

function Invoke-VsDevCommand {
    param(
        [Parameter(Mandatory)][string]$VcVars,
        [Parameter(Mandatory)][string]$Command
    )
    $batch = @"
@echo off
call "$VcVars" >nul
$Command
exit /b %ERRORLEVEL%
"@
    $tmp = Join-Path $env:TEMP ("nyfm-build-" + [guid]::NewGuid().ToString("n") + ".cmd")
    Set-Content -Path $tmp -Value $batch -Encoding ASCII
    try {
        & cmd.exe /c $tmp
        if ($LASTEXITCODE -ne 0) {
            throw "Comando falhou (exit $LASTEXITCODE): $Command"
        }
    }
    finally {
        Remove-Item $tmp -ErrorAction SilentlyContinue
    }
}

function Get-DumpbinFromVcVars([string]$VcVars) {
    $tmp = Join-Path $env:TEMP ("nyfm-dumpbin-" + [guid]::NewGuid().ToString("n") + ".txt")
    $batch = @"
@echo off
call "$VcVars" >nul
where dumpbin.exe
"@
    $cmd = Join-Path $env:TEMP ("nyfm-where-" + [guid]::NewGuid().ToString("n") + ".cmd")
    Set-Content -Path $cmd -Value $batch -Encoding ASCII
    try {
        $line = (& cmd.exe /c $cmd | Where-Object { $_ -like "*dumpbin.exe" } | Select-Object -First 1)
        if ($line) { return $line.Trim() }
    }
    finally {
        Remove-Item $cmd -ErrorAction SilentlyContinue
        Remove-Item $tmp -ErrorAction SilentlyContinue
    }
    throw "dumpbin.exe não encontrado após vcvars64"
}

function Copy-AppLocalCrt([string]$DeployDir, [string]$VcVars) {
    $vsRoot = Split-Path (Split-Path (Split-Path (Split-Path $VcVars)))
    $redistRoot = Join-Path $vsRoot "VC\Redist\MSVC"
    if (-not (Test-Path $redistRoot)) {
        Write-Warning "Pasta VC\Redist\MSVC não encontrada; confiando no --compiler-runtime do windeployqt"
        return
    }
    $crt = Get-ChildItem -Path $redistRoot -Recurse -Directory -Filter "Microsoft.VC*.CRT" |
        Where-Object { $_.FullName -match '\\x64\\Microsoft\.VC\d+\.CRT$' -and $_.FullName -notmatch '\\spectre\\|\\onecore\\' } |
        Sort-Object FullName -Descending |
        Select-Object -First 1
    if (-not $crt) {
        Write-Warning "Microsoft.VC*.CRT (x64) não encontrado"
        return
    }
    Write-Host "CRT de app-local: $($crt.FullName)"
    Get-ChildItem $crt.FullName -File -Filter "*.dll" | ForEach-Object {
        Copy-Item $_.FullName -Destination $DeployDir -Force
    }
}

function Test-DeployDependencies {
    param(
        [Parameter(Mandatory)][string]$Dumpbin,
        [Parameter(Mandatory)][string]$DeployDir,
        [Parameter(Mandatory)][string]$ExePath
    )

    $systemAllow = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    @(
        "KERNEL32.dll","KERNELBASE.dll","USER32.dll","GDI32.dll","SHELL32.dll","ADVAPI32.dll",
        "OLE32.dll","OLEAUT32.dll","COMDLG32.dll","COMCTL32.dll","SHLWAPI.dll","UXTHEME.dll",
        "DWMAPI.dll","WINMM.dll","IMM32.dll","VERSION.dll","SETUPAPI.dll","CFGMGR32.dll",
        "WS2_32.dll","DNSAPI.dll","IPHLPAPI.dll","NSI.dll","DHCPCSVC.dll","CRYPT32.dll",
        "BCRYPT.dll","NCRYPT.dll","SECUR32.dll","SECHOST.dll","NTDLL.dll","RPCRT4.dll",
        "MSVCRT.dll","ucrtbase.dll","MSVCP_WIN.dll","WINTRUST.dll","NETAPI32.dll","SAMLIB.dll",
        "USERENV.dll","PROFAPI.dll","WTSAPI32.dll","PSAPI.DLL","PDH.dll","WEVTAPI.dll",
        "TDH.dll","dbghelp.dll","powrprof.dll","POWRPROF.dll","AUTHZ.dll","WLDAP32.dll",
        "NORMALIZ.dll","IPHLPAPI.DLL","dxgi.dll","d3d11.dll","d3d12.dll","d3d9.dll",
        "dcomp.dll","DWrite.dll","d2d1.dll","DXCORE.dll","opengl32.dll","glu32.dll",
        "gdi32full.dll","win32u.dll","windows.storage.dll","wintypes.dll","SHCORE.dll",
        "PROPSYS.dll","MFPLAT.dll","MF.dll","RTWorkQ.dll","AVRT.dll","mmdevapi.dll",
        "bcryptprimitives.dll","CRYPTBASE.dll","SspiCli.dll","DEVOBJ.dll",
        "INPUT.dll","hid.dll","XInput1_4.dll","dwmapi.dll","COMBASE.dll",
        "clbcatq.dll","msctf.dll","kernel.appcore.dll","nsi.dll","IPHLPAPI.dll",
        "WINHTTP.dll","WINNSI.dll","dhcpcsvc6.dll","WKSCLI.dll","SRVCLI.dll",
        "CONCRT140.dll",
        "MPR.dll","icuuc.dll","icuin.dll","icudt.dll","icu.dll"
    ) | ForEach-Object { [void]$systemAllow.Add($_) }

    # ADL vem do driver da AMD - não deve ser empacotada.
    $forbidden = @("atiadlxx.dll","atiadlxy.dll","amdadlxx.dll","Qt6Adlx.dll")

    $deployNames = Get-ChildItem $DeployDir -Recurse -File | ForEach-Object { $_.Name }
    $deploySet = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $deployNames | ForEach-Object { [void]$deploySet.Add($_) }

    $queue = [System.Collections.Generic.Queue[string]]::new()
    $seen = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $queue.Enqueue($ExePath)
    [void]$seen.Add([IO.Path]::GetFileName($ExePath))

    $missing = New-Object System.Collections.Generic.List[string]
    $external = New-Object System.Collections.Generic.List[string]
    $forbiddenHit = New-Object System.Collections.Generic.List[string]
    $report = New-Object System.Collections.Generic.List[string]

    while ($queue.Count -gt 0) {
        $file = $queue.Dequeue()
        $out = & $Dumpbin /dependents $file 2>&1 | ForEach-Object { "$_" }
        $deps = @()
        foreach ($line in $out) {
            if ($line -match '^\s+([A-Za-z0-9_\-\.]+\.dll)\s*$') {
                $deps += $Matches[1]
            }
        }
        $report.Add(("--- {0} ---" -f (Resolve-Path $file).Path))
        foreach ($d in $deps) { $report.Add("  $d") }

        foreach ($d in $deps) {
            if ($forbidden -contains $d) {
                $forbiddenHit.Add("$([IO.Path]::GetFileName($file)) -> $d")
                continue
            }
            if ($systemAllow.Contains($d) -or $d -match '^api-ms-win-' -or $d -match '^ext-ms-' -or $d -match '^vcruntime\d' -or $d -match '^msvcp\d' -or $d -match '^VCRUNTIME\d' -or $d -match '^MSVCP\d') {
                # CRT deve estar na pasta de deploy (app-local) ou no sistema. Se for CRT, conferir cópia.
                if ($d -match '^(vcruntime|msvcp|concrt|vccorlib)\d' ) {
                    if (-not $deploySet.Contains($d)) {
                        $missing.Add("$([IO.Path]::GetFileName($file)) -> $d (CRT ausente no pacote)")
                    }
                }
                continue
            }
            if ($deploySet.Contains($d)) {
                if ($seen.Add($d)) {
                    $resolved = Get-ChildItem $DeployDir -Recurse -File | Where-Object { $_.Name -ieq $d } | Select-Object -First 1
                    if ($resolved) { $queue.Enqueue($resolved.FullName) }
                }
                continue
            }
            $external.Add("$([IO.Path]::GetFileName($file)) -> $d")
            $missing.Add("$([IO.Path]::GetFileName($file)) -> $d")
        }
    }

    $reportPath = Join-Path $DeployDir "dep-report.txt"
    $report | Set-Content -Path $reportPath -Encoding UTF8
    Write-Host "Relatório de dependências: $reportPath"

    if ($forbiddenHit.Count -gt 0) {
        throw ("Pacote contém/depende de DLL de driver que não deve ser enviada: " + ($forbiddenHit -join "; "))
    }
    if ($missing.Count -gt 0) {
        $msg = "Dependências não empacotadas (a máquina limpa pode falhar):`n  " + ($missing -join "`n  ")
        throw $msg
    }
    Write-Host "dumpbin: todas as dependências não-sistema estão no pacote."
}

function Get-OfficialPawnIoSetup([string]$RepoRoot) {
    <#
      Baixa o PawnIO_setup.exe oficial (latest no GitHub namazso/PawnIO.Setup),
      confere o digest SHA256 publicado no release e a assinatura Authenticode.
      O binário fica em third_party/download/pawnio/ (gitignored). NÃO executa o setup.
    #>
    $cacheDir = Join-Path $RepoRoot "third_party\download\pawnio"
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null

    $headers = @{
        "User-Agent" = "NyFusionMonitor-installer-build"
        "Accept"     = "application/vnd.github+json"
    }
    $rel = Invoke-RestMethod -Uri "https://api.github.com/repos/namazso/PawnIO.Setup/releases/latest" -Headers $headers
    $asset = @($rel.assets) | Where-Object { $_.name -eq "PawnIO_setup.exe" } | Select-Object -First 1
    if (-not $asset) {
        throw "O release $($rel.tag_name) de namazso/PawnIO.Setup não tem PawnIO_setup.exe"
    }

    $expected = $null
    if ($asset.digest -match 'sha256:([0-9A-Fa-f]{64})') {
        $expected = $Matches[1].ToUpperInvariant()
    }

    $dest = Join-Path $cacheDir "PawnIO_setup.exe"
    $metaPath = Join-Path $cacheDir "PawnIO_setup.verified.txt"
    $needDownload = $true
    if (Test-Path $dest) {
        $existing = (Get-FileHash -Path $dest -Algorithm SHA256).Hash.ToUpperInvariant()
        if ($expected -and $existing -eq $expected) {
            $needDownload = $false
            Write-Host "Cache do PawnIO_setup.exe reutilizado (SHA256 $existing)."
        }
    }
    if ($needDownload) {
        Write-Host "Baixando $($rel.tag_name) de $($asset.browser_download_url)"
        Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $dest -UseBasicParsing -Headers @{ "User-Agent" = "NyFusionMonitor-installer-build" }
    }

    $hash = (Get-FileHash -Path $dest -Algorithm SHA256).Hash.ToUpperInvariant()
    if ($expected -and $hash -ne $expected) {
        throw "SHA256 do PawnIO_setup.exe ($hash) não confere com o digest do GitHub ($expected)."
    }

    $sig = Get-AuthenticodeSignature -FilePath $dest
    if ($sig.Status -ne "Valid") {
        throw "Assinatura Authenticode inválida para PawnIO_setup.exe: $($sig.Status) $($sig.StatusMessage)"
    }
    $subject = $sig.SignerCertificate.Subject
    if ($subject -notmatch 'namazso') {
        throw "O signatário Authenticode não parece ser namazso: $subject"
    }

    $meta = @"
version=$($rel.tag_name)
url=$($asset.browser_download_url)
size=$($asset.size)
sha256=$hash
githubDigest=$expected
authenticodeStatus=$($sig.Status)
signerSubject=$subject
signerIssuer=$($sig.SignerCertificate.Issuer)
thumbprint=$($sig.SignerCertificate.Thumbprint)
notBefore=$($sig.SignerCertificate.NotBefore.ToString('o'))
notAfter=$($sig.SignerCertificate.NotAfter.ToString('o'))
verifiedAt=$([DateTimeOffset]::Now.ToString('o'))
silentSwitch=-install -silent
validExitCodes=0,3010
"@
    Set-Content -Path $metaPath -Value $meta -Encoding UTF8
    Write-Host "PawnIO setup $($rel.tag_name): SHA256=$hash Authenticode=$($sig.Status) signer=$subject"
    return $dest
}

# ── Fluxo principal ────────────────────────────────────────────────────────
$RepoRoot = Get-RepoRoot
$Ver = Get-ProjectVersionInfo $RepoRoot
$VcVars = Find-VcVars64
$CMake = Find-CMake $VcVars
$Windeploy = Join-Path $QtPrefix "bin\windeployqt.exe"
if (-not (Test-Path $Windeploy)) { throw "windeployqt não encontrado em $Windeploy" }
$ISCC = Find-ISCC
$Dumpbin = $null

$BuildDir = Join-Path $RepoRoot "out\build\x64-release-dist"
$ExePath = Join-Path $RepoRoot "bin\Release\ny_fusion_monitor.exe"
$DeployDir = Join-Path $RepoRoot "out\deploy\windows-x64"
$InstallerDir = Join-Path $RepoRoot "out\installer"
$Iss = Join-Path $PSScriptRoot "NyFusionMonitor.iss"

Write-Host "NyFusion Monitor - empacotamento Windows"
Write-Host "  versão (CMake): $($Ver.Display) (numérica $($Ver.Numeric))"
Write-Host "  raiz:           $RepoRoot"
Write-Host "  Qt:             $QtPrefix"
Write-Host "  CMake:          $CMake"
Write-Host "  vcvars:         $VcVars"
Write-Host "  Inno ISCC:      $ISCC"

if (-not $SkipBuild) {
    Write-Step "Configurando Release (out/build/x64-release-dist)"
    New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
    $cfg = "`"$CMake`" -S `"$RepoRoot`" -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=`"$QtPrefix`""
    Invoke-VsDevCommand -VcVars $VcVars -Command $cfg

    Write-Step "Compilando Release"
    $bld = "`"$CMake`" --build `"$BuildDir`" --parallel"
    Invoke-VsDevCommand -VcVars $VcVars -Command $bld
}

if (-not (Test-Path $ExePath)) {
    throw "Executável Release não encontrado: $ExePath"
}

Write-Step "Preparando pasta de deploy ($DeployDir)"
if (Test-Path $DeployDir) { Remove-Item $DeployDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DeployDir | Out-Null
Copy-Item $ExePath -Destination (Join-Path $DeployDir "ny_fusion_monitor.exe")

Write-Step "windeployqt (--release --compiler-runtime)"
$qtBin = Join-Path $QtPrefix "bin"
$wdCmd = "set `"PATH=$qtBin;%PATH%`" && `"$Windeploy`" --release --compiler-runtime --no-translations --verbose 1 `"$(Join-Path $DeployDir 'ny_fusion_monitor.exe')`""
Invoke-VsDevCommand -VcVars $VcVars -Command $wdCmd

Write-Step "Copiando CRT MSVC para a pasta do app (instalação por usuário sem vc_redist elevado)"
Copy-AppLocalCrt -DeployDir $DeployDir -VcVars $VcVars

# O --compiler-runtime do windeployqt tambem copia vc_redist.x64.exe (~18 MB).
# Nao embarcamos esse instalador: o CRT ja vai app-local (funciona sem admin).
Get-ChildItem $DeployDir -Filter "vc_redist*.exe" | Remove-Item -Force

Write-Step "Copiando licenças e módulos PawnIO"
$licDir = Join-Path $DeployDir "licenses"
New-Item -ItemType Directory -Force -Path $licDir | Out-Null
Copy-Item (Join-Path $RepoRoot "LICENSE") (Join-Path $DeployDir "LICENSE.txt") -Force
$qrLic = Join-Path $RepoRoot "third_party\qrcodegen\LICENSE.txt"
if (Test-Path $qrLic) {
    Copy-Item $qrLic (Join-Path $licDir "qrcodegen-LICENSE.txt") -Force
}
$pmLic = Join-Path $RepoRoot "bin\Release\licenses\PresentMon-LICENSE.txt"
if (Test-Path $pmLic) {
    Copy-Item $pmLic (Join-Path $licDir "PresentMon-LICENSE.txt") -Force
}
$pawnLic = Join-Path $RepoRoot "packaging\windows\licenses\PawnIO-LICENSE.txt"
if (-not (Test-Path $pawnLic)) { throw "Falta a licença do PawnIO em $pawnLic" }
Copy-Item $pawnLic (Join-Path $licDir "PawnIO-LICENSE.txt") -Force
$pawnCopying = Join-Path $RepoRoot "packaging\windows\licenses\PawnIO-COPYING.txt"
if (Test-Path $pawnCopying) {
    Copy-Item $pawnCopying (Join-Path $licDir "PawnIO-COPYING.txt") -Force
}

$pawnSrc = Join-Path $RepoRoot "bin\Release\pawnio"
$pawnDst = Join-Path $DeployDir "pawnio"
if (Test-Path $pawnSrc) {
    New-Item -ItemType Directory -Force -Path $pawnDst | Out-Null
    Copy-Item (Join-Path $pawnSrc "*") $pawnDst -Force
} else {
    Write-Warning "Pasta pawnio não encontrada em bin\Release (módulos IntelMSR/LpcIO)."
}

Write-Step "Obtendo o instalador oficial do PawnIO (somente download e verificação; não executa)"
$PawnIoSetup = Get-OfficialPawnIoSetup -RepoRoot $RepoRoot

# Não levar PDBs / arquivos de desenvolvimento para o instalador.
Get-ChildItem $DeployDir -Recurse -Include *.pdb,*.ilk,*.lib,*.exp,*.obj | Remove-Item -Force -ErrorAction SilentlyContinue

Write-Step "Conferindo dependências com dumpbin /dependents"
$Dumpbin = Get-DumpbinFromVcVars $VcVars
Test-DeployDependencies -Dumpbin $Dumpbin -DeployDir $DeployDir -ExePath (Join-Path $DeployDir "ny_fusion_monitor.exe")

Write-Step "Compilando o instalador (Inno Setup)"
New-Item -ItemType Directory -Force -Path $InstallerDir | Out-Null
# Remove relatório interno do pacote para não embarcá-lo no setup.
$depReport = Join-Path $DeployDir "dep-report.txt"
$depReportCopy = Join-Path $InstallerDir "dep-report.txt"
if (Test-Path $depReport) {
    Copy-Item $depReport $depReportCopy -Force
    Remove-Item $depReport -Force
}

$isccCmd = "`"$ISCC`" /O`"$InstallerDir`" /DMyNumericVersion=$($Ver.Numeric) /DMyPreRelease=$($Ver.PreRelease) /DDeployDir=`"$DeployDir`" /DRepoRoot=`"$RepoRoot`" /DPawnIoSetup=`"$PawnIoSetup`" `"$Iss`""
Invoke-VsDevCommand -VcVars $VcVars -Command $isccCmd

$setup = Get-ChildItem $InstallerDir -Filter "$($Ver.OutputBase).exe" | Select-Object -First 1
if (-not $setup) { throw "O Inno Setup não gerou o instalador esperado em $InstallerDir" }

Write-Host ""
Write-Host "Instalador pronto:" -ForegroundColor Green
Write-Host "  $($setup.FullName)"
Write-Host ("  tamanho: {0:N1} MB ({1} bytes)" -f ($setup.Length / 1MB), $setup.Length)
Write-Host "Para instalar em outro PC, execute esse .exe (escolha Program Files ou só este usuário)."

