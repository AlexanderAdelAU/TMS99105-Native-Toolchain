# =============================================================================
# make_R99_SBC.ps1
# R99.EXE BUILD (OVL99 paged EXE) - TMS99105 SBC
#
# Project layout:
#   .\src\       R99 resident C sources, R99-local headers, OVL99 glue
#   .\src\overlays\  the overlay pages (one 4K page per module)
#   .\OVLMAP.TXT  the overlay map link99 -Y reads
#   .\Include\   Small-C / tool-chain headers
#   .\Lib\       corrected I/O sources plus support objects/libraries
#   .\toolchain\ authoritative Windows-hosted cross tools
#
# Build layout:
#   Everything required to build is copied FLAT into .\build\
#   and the complete build is performed there.
#
# Target output:
#   .\build\R99.EXE
#
# R99.c contains main() and is compiled WITHOUT -M.
# All other R99 C modules are compiled WITH -M.
#
# ONE R99DATA MODULE OWNS SHARED STORAGE: overlay modules hold no data.
# OVERLAYS (OVLMAP.TXT):
#   SYM   C/2 D/1          the symbol table at >C000 (guest, no code)
#   HOT   8/2 9/2 A/2 B/2  what every line needs: scanner, lines and
#                          symbols, expressions, object output
#   COLD  8/3 9/3 A/3      command line, statistics, fopen/fclose, INCLUDE,
#                          module header and symbol records
# link99 must be 3.10.3 or later (-Y, pages per segment).
# FINAL R99.EXE IS COPIED TO THE SBC MONITOR PROJECT
# =============================================================================

$ErrorActionPreference = "Stop"
$BuildScriptVersion = "R99-SBC-EXE-OVL99-20261228"
Set-StrictMode -Version 2.0
Set-Location -LiteralPath $PSScriptRoot

$Root       = $PSScriptRoot
$SourceDir  = Join-Path $Root "src"
$OverlayDir = Join-Path $SourceDir "overlays"
$OverlayMap = Join-Path $Root "OVLMAP.TXT"
$IncludeDir = Join-Path $Root "Include"
$LibDir     = Join-Path $Root "Lib"
$BuildDir   = Join-Path $Root "build"
#  Host toolchain.  These are the WINDOWS/PC tools and are deliberately
#  kept in their own folder so they are never confused with the SBC
#  self-hosted equivalents of the same name.  They are copied into
#  build\ at staging time, so every invocation below stays ".\tool.exe".
$ToolchainDir = Join-Path $Root "toolchain"
$Tools        = @("smallcp.exe", "r99.exe", "drel.exe", "link99.exe")
$DeployDir  = "C:\Development-W11DEV\Eclipse Workspace\TMS99105_SBC\MONITOR"

$MainModule = "R99"

# Resident C modules (>1000-7FFF).
$Modules = @(
    "R99GET",
    "R99TBLS",
    "mess",
    "R99DATA",
    "R99ASMLN",
    "R99PUT"
)

# Resident assembly: the OVL99 manager and call gate, and symmap().
$AsmModules = @(
    "OVLMGR",
    "OVCALL",
    "R99OVL"
)

# Overlay C modules, one 4K page each (OVLMAP.TXT places them).  OVL_IO is
# IOOPEN.C with an AORG in front, written into build\ by this script.
$OverlayModules = @(
    "OVL_TOK",
    "OVL_LINE",
    "OVL_EVAL",
    "OVL_REL",
    "OVL_START",
    "OVL_IO",
    "OVL_INC"
)

# Marker modules for the symbol-table pages: no bytes, only a segment.
$MarkerModules = @(
    "OVL_SYMC",
    "OVL_SYMD"
)

# IOLIB99 is rebuilt from source for every R99 build.  Do not link the
# historical iolib99.LIB: it can silently re-introduce the pre-standard
# newline and fclose semantics.
$RuntimeModules = @(
    "IOCORE",
    "IOREAD",
    "IOWRITE",
    "IOSEEK"
)

$RuntimeSupport = @(
    "call.R99",
    "cbdos.R99"
)

$Libraries = @(
    "clib99.LIB",
    "strlib99.LIB"
)

$RequiredSource = @(
    "R99.c",
    "R99GET.c",
    "R99TBLS.c",
    "mess.c",
    "R99DATA.c",
    "R99ASMLN.c",
    "R99PUT.c",
    "R99CFG.h",
    "R99Ext.h",
    "R99gbl.h",
    "REL99.h",
    "OVLMGR.A99",
    "OVCALL.A99",
    "R99OVL.A99"
)

$RequiredOverlay = @(
    "OVL_TOK.c",
    "OVL_LINE.c",
    "OVL_EVAL.c",
    "OVL_REL.c",
    "OVL_START.c",
    "OVL_INC.c",
    "OVL_SYMC.A99",
    "OVL_SYMD.A99"
)

$RequiredRuntime = @(
    "IOCORE.C",
    "IOOPEN.C",
    "IOREAD.C",
    "IOWRITE.C",
    "IOSEEK.C",
    "IODEFS.H",
    "stdio.h",
    "call.R99",
    "cbdos.R99",
    "clib99.LIB",
    "clib99.NDX",
    "strlib99.LIB",
    "strlib99.NDX"
)

function Require-File {
    param([Parameter(Mandatory=$true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "*** BUILD FAILED: required file is missing: $Path"
    }
}

function Require-Directory {
    param([Parameter(Mandatory=$true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "*** BUILD FAILED: required directory is missing: $Path"
    }
}

function Compile-C {
    param(
        [Parameter(Mandatory=$true)][string]$Name,
        [switch]$Main,
        [switch]$AsmVer
    )

    Remove-Item -LiteralPath ".\$Name.A99" -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath ".\$Name.smallc.log" -Force -ErrorAction SilentlyContinue

    Write-Host ""
    Write-Host "================================================"

    if ($Main) {
        $args = @("-C", $Name)
        Write-Host "Compiling $Name.c  [MAIN - NO -M]"
    }
    elseif ($AsmVer) {
        $args = @("-C", "-M", "-DASMVER", $Name)
        Write-Host "Compiling $Name.c  [MODULE -M, ASMVER]"
    }
    else {
        $args = @("-C", "-M", $Name)
        Write-Host "Compiling $Name.c  [MODULE -M]"
    }

    Write-Host (".\smallcp.exe " + ($args -join " "))
    Write-Host "================================================"

    # STREAM every compiler line to the console while also saving it.
    # No Out-String buffering.
    & .\smallcp.exe @args 2>&1 |
        Tee-Object -FilePath ".\$Name.smallc.log"

    $compilerExit = $LASTEXITCODE

    Write-Host ""
    Write-Host "Small-C exit code: $compilerExit"
    Write-Host "Small-C log:       $Name.smallc.log"

    if ($compilerExit -ne 0) {
        throw "*** BUILD FAILED: Small-C exit code $compilerExit compiling $Name.c"
    }

    Require-File ".\$Name.A99"
}

function Assemble-R99 {
    param([Parameter(Mandatory=$true)][string]$Name)

    Remove-Item -LiteralPath ".\$Name.R99" -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath ".\$Name.L99" -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath ".\$Name.r99.log" -Force -ErrorAction SilentlyContinue

    Write-Host ""
    Write-Host "================================================"
    Write-Host "Assembling $Name.A99"
    Write-Host ".\r99.exe $Name SCHCLC"
    Write-Host "================================================"

    # STREAM assembler output to console and keep a copy.
    & .\r99.exe $Name SCHCLC 2>&1 |
        Tee-Object -FilePath ".\$Name.r99.log"

    $assemblerExit = $LASTEXITCODE

    Write-Host ""
    Write-Host "R99 exit code: $assemblerExit"
    Write-Host "R99 log:       $Name.r99.log"

    if ($assemblerExit -ne 0) {
        throw "*** BUILD FAILED: R99 exit code $assemblerExit assembling $Name.A99"
    }

    Require-File ".\$Name.R99"
}

# -----------------------------------------------------------------------------
# 1. Verify project layout
# -----------------------------------------------------------------------------

Write-Output ""
Write-Output "================================================"
Write-Output "R99 EXE BUILD (OVL99)"
Write-Output "SCRIPT VERSION: $BuildScriptVersion"
Write-Output "================================================"
Write-Output "Project: $Root"
Write-Output "Build:   $BuildDir"

Require-Directory $SourceDir
Require-Directory $IncludeDir
Require-Directory $LibDir

foreach ($name in $RequiredSource) {
    Require-File (Join-Path $SourceDir $name)
}

Require-Directory $OverlayDir
foreach ($name in $RequiredOverlay) {
    Require-File (Join-Path $OverlayDir $name)
}
Require-File $OverlayMap

foreach ($name in $RequiredRuntime) {
    Require-File (Join-Path $LibDir $name)
}

Require-Directory $ToolchainDir

foreach ($tool in $Tools) {
    Require-File (Join-Path $ToolchainDir $tool)
}

# -----------------------------------------------------------------------------
# 2. Recreate build and copy EVERYTHING needed into it
#
# Copy order is deliberate:
#   Include first
#   Lib second
#   src LAST
#
# src\REL99.h is the R99 source-tree header and must win over any
# Include\rel99.h name collision on Windows.
# -----------------------------------------------------------------------------

Write-Output ""
Write-Output "================================================"
Write-Output "Preparing flat build directory"
Write-Output "================================================"

if (Test-Path -LiteralPath $BuildDir) {
    Remove-Item -LiteralPath $BuildDir -Recurse -Force
}

New-Item -Path $BuildDir -ItemType Directory -Force | Out-Null

Write-Output "Copy Include\* -> build\"
Copy-Item -Path (Join-Path $IncludeDir "*") -Destination $BuildDir -Recurse -Force

Write-Output "Copy Lib\*     -> build\"
Copy-Item -Path (Join-Path $LibDir "*") -Destination $BuildDir -Recurse -Force

Write-Output "Copy src\*     -> build\"
Copy-Item -Path (Join-Path $SourceDir "*.*") -Destination $BuildDir -Force

Write-Output "Copy src\overlays\* -> build\"
Copy-Item -Path (Join-Path $OverlayDir "*") -Destination $BuildDir -Force

Write-Output "Copy OVLMAP.TXT -> build\"
Copy-Item -LiteralPath $OverlayMap -Destination $BuildDir -Force

# OVL_IO: the IOLIB99 open/close module as a COLD overlay page.  IOOPEN.C
# stays the one source; only its page's AORG is put in front of it here.
Write-Output "Write build\OVL_IO.C (AORG 09000H + IOOPEN.C)"
$ioOpenSource = Get-Content -LiteralPath (Join-Path $BuildDir "IOOPEN.C") -Raw
$ovlIo = "#asm`r`n`tAORG 09000H`r`n#endasm`r`n" + $ioOpenSource
Set-Content -LiteralPath (Join-Path $BuildDir "OVL_IO.C") -Value $ovlIo -NoNewline

Write-Output "Copy toolchain\*.exe -> build\"
foreach ($tool in $Tools) {
    Copy-Item -LiteralPath (Join-Path $ToolchainDir $tool) -Destination $BuildDir -Force
}

# Remove copied products from any previous source-tree build so stale files
# cannot make a failed build look successful.
foreach ($module in @($MainModule) + $Modules + $RuntimeModules + $OverlayModules) {
    Remove-Item -LiteralPath (Join-Path $BuildDir "$module.A99") -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $BuildDir "$module.R99") -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $BuildDir "$module.L99") -Force -ErrorAction SilentlyContinue
}

Remove-Item -LiteralPath (Join-Path $BuildDir "R99.EXE") -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path $BuildDir "link99.log") -Force -ErrorAction SilentlyContinue

# Check that the corrected runtime sources/support and libraries made it into build.
foreach ($name in $RequiredRuntime) {
    Require-File (Join-Path $BuildDir $name)
}

foreach ($tool in $Tools) {
    Require-File (Join-Path $BuildDir $tool)
}

# C text-stream contract shared by Small-C, IOLIB99 and SBC_R99.
$ioReadText  = Get-Content -LiteralPath (Join-Path $BuildDir "IOREAD.C") -Raw
$ioWriteText = Get-Content -LiteralPath (Join-Path $BuildDir "IOWRITE.C") -Raw
$ioOpenText  = Get-Content -LiteralPath (Join-Path $BuildDir "IOOPEN.C") -Raw
#  source_rewind() and the INCLUDE reader are in the overlay pages now.
$r99GetText  = (Get-Content -LiteralPath (Join-Path $BuildDir "R99GET.c") -Raw) +
               (Get-Content -LiteralPath (Join-Path $BuildDir "OVL_LINE.c") -Raw) +
               (Get-Content -LiteralPath (Join-Path $BuildDir "OVL_INC.c") -Raw)
$r99PutText  = Get-Content -LiteralPath (Join-Path $BuildDir "R99PUT.c") -Raw

if ($ioReadText -notmatch '(?s)if\(c == CR\).*return LF' -or
    $ioReadText -notmatch '(?s)\*p\+\+ = c;.*if\(c == LF\) break;') {
    throw "*** BUILD FAILED: IOREAD does not normalize text input/store fgets newline"
}
if ($ioWriteText -notmatch '(?s)if\(value == LF\).*putb\(CR' -or
    $ioWriteText -notmatch '(?s)puts\(buf\).*fputs\(buf, stdout\).*putchar\(LF\)') {
    throw "*** BUILD FAILED: IOWRITE does not implement C newline/puts semantics"
}
if ($ioOpenText -notmatch '(?s)fclose\(unit\).*?if\(_fchk\(index\) == MREAD\).*?return 0;.*?return EOF;.*?return 0;') {
    throw "*** BUILD FAILED: IOOPEN fclose is not the standard 0/EOF implementation"
}
if ($r99GetText -match 'seek\(fd' -or
    $r99GetText -match 'fclose\(fd\)' -or
    $r99GetText -notmatch 'lseek\(sorbuf\.fd, 0, 0\)') {
    throw "*** BUILD FAILED: R99 source rewind must use lseek, not close/reopen"
}

# IOSEEK ASMVER uses Small-C's stack-based CALL convention.  Any helper
# entered with CALL must return with RET; RT is only for BL/R11 leaf calls.
$ioSeekText = Get-Content -LiteralPath (Join-Path $BuildDir "IOSEEK.C") -Raw
if ($ioSeekText -match '(?m)^\s*RT\s*$') {
    throw "*** BUILD FAILED: IOSEEK contains RT in CALL-based assembly; use RET"
}
if ($r99PutText -match 'fclose\(dskbuf->fd\) == 0') {
    throw "*** BUILD FAILED: R99 output still assumes the historical inverted fclose contract"
}

# -----------------------------------------------------------------------------
# 3. Build entirely inside build\
# -----------------------------------------------------------------------------

Push-Location -LiteralPath $BuildDir

try {
    # -------------------------------------------------------------------------
    # Small-C
    # -------------------------------------------------------------------------

    Compile-C $MainModule -Main

    foreach ($module in $Modules) {
        Compile-C $module
    }

    foreach ($module in $OverlayModules) {
        Compile-C $module
    }

    # Rebuild the C I/O runtime from the compliant sources staged from Lib\.
    # This deliberately replaces the old precompiled iolib99.LIB path.
    foreach ($module in $RuntimeModules) {
        if ($module -eq "IOSEEK") {
            Compile-C $module -AsmVer
        }
        else {
            Compile-C $module
        }
    }

    # -------------------------------------------------------------------------
    # R99
    # -------------------------------------------------------------------------

    foreach ($module in @($MainModule) + $Modules + $RuntimeModules + $AsmModules + $OverlayModules + $MarkerModules) {
        Assemble-R99 $module
    }

    # -------------------------------------------------------------------------
    # DREL - decode every R99 object in build\
    #
    # Default DREL mode is the REL/LIB object dump.  Dump the newly built
    # R99 program and I/O runtime modules.  Stream output to the console and retain one
    # combined log.
    # -------------------------------------------------------------------------

    Write-Output ""
    Write-Output "================================================"
    Write-Output "DREL - R99 OBJECT DUMP"
    Write-Output "================================================"

    $DrelLog = Join-Path $BuildDir "drel_dump.log"
    Remove-Item -LiteralPath $DrelLog -Force -ErrorAction SilentlyContinue

    $R99Objects = @($MainModule) + $Modules + $RuntimeModules + $AsmModules + $OverlayModules + $MarkerModules

    foreach ($module in $R99Objects) {
        $obj = Get-Item -LiteralPath (Join-Path $BuildDir "$module.R99")
        $header = @(
            "",
            "================================================",
            ("DREL DUMP: {0}" -f $obj.Name),
            "================================================"
        )

        $header | Tee-Object -FilePath $DrelLog -Append

        & .\drel.exe $obj.Name 2>&1 |
            Tee-Object -FilePath $DrelLog -Append

        $drelExit = $LASTEXITCODE

        Write-Output ""
        Write-Output ("DREL exit code for {0}: {1}" -f $obj.Name, $drelExit)

        if ($drelExit -ne 0) {
            throw "*** BUILD FAILED: DREL exit code $drelExit dumping $($obj.Name)"
        }
    }

    Write-Output ""
    Write-Output ("DREL combined dump: {0}" -f $DrelLog)
    Write-Output ""

    # Verify that the freshly assembled runtime really exports the symbols
    # R99 depends on.  This catches an accidental return to a stale IOLIB.
    $drelText = Get-Content -LiteralPath $DrelLog -Raw
    if ($drelText -notmatch '(?im)entry:\s+fclose\b') {
        throw "*** BUILD FAILED: rebuilt OVL_IO.R99 (IOOPEN) does not export fclose"
    }
    if ($drelText -notmatch '(?im)entry:\s+lseek\b') {
        throw "*** BUILD FAILED: rebuilt IOSEEK.R99 does not export lseek"
    }

    # -------------------------------------------------------------------------
    # LINK99 - one paged EXE (OVL99)
    #
    #   link99 -O1000 -S -M -YOVLMAP.TXT R99.EXE <resident> <libraries> <overlays>
    #
    # The libraries come BEFORE the overlays, so every member they supply is
    # placed below the window: a module loaded after the overlays would sit
    # above them, and link99 refuses that.  toupper() is called only from
    # overlay code; R99OVL.A99 references it so it is loaded resident.
    # -------------------------------------------------------------------------

    Write-Output ""
    Write-Output "================================================"
    Write-Output "LINK99 - R99.EXE"
    Write-Output "================================================"

    $LinkArgs = @(
        "-O1000",
        "-S",
        "-M",
        "-YOVLMAP.TXT",
        "R99.EXE",
        "R99.R99"
    )

    $LinkArgs += ($Modules | ForEach-Object { "$_.R99" })
    $LinkArgs += $RuntimeSupport[0]
    $LinkArgs += ($RuntimeModules | ForEach-Object { "$_.R99" })
    $LinkArgs += $RuntimeSupport[1]
    $LinkArgs += ($AsmModules | ForEach-Object { "$_.R99" })
    $LinkArgs += $Libraries
    $LinkArgs += ($OverlayModules | ForEach-Object { "$_.R99" })
    $LinkArgs += ($MarkerModules | ForEach-Object { "$_.R99" })

    Write-Output (".\link99.exe " + ($LinkArgs -join " "))

    Remove-Item -LiteralPath ".\link99.log" -Force -ErrorAction SilentlyContinue

    # Stream LINK99 output live so a long link does not look like a hang,
    # while retaining the complete output in link99.log.
    & .\link99.exe @LinkArgs 2>&1 |
        Tee-Object -FilePath ".\link99.log"

    $linkExit = $LASTEXITCODE
    $linkLog = Get-Content -LiteralPath ".\link99.log" -Raw

    Write-Output ""
    Write-Output ("LINK99 exit code: {0}" -f $linkExit)

    if ($linkExit -ne 0) {
        throw "*** BUILD FAILED: LINK99 exit code $linkExit"
    }

    if ($linkLog -match '(?im)^\s*-\s*Unresolved:' -or
        $linkLog -match '(?im)^\s*-\s*Error:'      -or
        $linkLog -match '(?im)^\s*\*{3}\s*FATAL\b') {
        throw "*** BUILD FAILED: LINK99 reported a link error"
    }

    if ($linkLog -notmatch 'Version 3\.(1\d|10\.([3-9]|\d\d))') {
        throw "*** BUILD FAILED: toolchain\link99.exe must be 3.10.3 or later (-Y, pages per segment)"
    }

    Require-File ".\R99.EXE"

    # -------------------------------------------------------------------------
    # The overlay table link99 built, checked against what R99 depends on.
    # R99OVL.A99 maps SYM (ID 1) and HOT (ID 2) by number, and the symbol
    # table is at >C000 (R99CFG.h SYMBASE).
    # -------------------------------------------------------------------------

    Write-Output ""
    Write-Output "================================================"
    Write-Output "OVERLAY TABLE AUDIT"
    Write-Output "================================================"

    $rows = @{}
    foreach ($l in ($linkLog -split "\r?\n")) {
        $m = [regex]::Match($l, '^\s*ID\s*(\d+)\s+(\S+)\s+seg/page((?:\s+[0-9A-F]/\d+)+)')
        if ($m.Success) {
            $rows[$m.Groups[2].Value] = @{ Id = [int]$m.Groups[1].Value; Row = ($m.Groups[3].Value.Trim() -replace '\s+', ' ') }
            Write-Output ("  " + $l.Trim())
        }
    }
    $expect = [ordered]@{
        SYM  = @{ Id = 1; Row = "C/2 D/1" }
        HOT  = @{ Id = 2; Row = "8/2 9/2 A/2 B/2" }
        COLD = @{ Id = 3; Row = "8/3 9/3 A/3" }
    }
    foreach ($k in $expect.Keys) {
        if (-not $rows.ContainsKey($k)) { throw "*** BUILD FAILED: link99 built no overlay $k" }
        if ($rows[$k].Id -ne $expect[$k].Id) { throw ("*** BUILD FAILED: {0} is ID {1}, R99OVL.A99 expects {2}" -f $k, $rows[$k].Id, $expect[$k].Id) }
        if ($rows[$k].Row -ne $expect[$k].Row) { throw ("*** BUILD FAILED: {0} maps {1}, expected {2}" -f $k, $rows[$k].Row, $expect[$k].Row) }
    }

    # Page budget: each overlay module must fit its 4K page.
    foreach ($ov in $OverlayModules) {
        $m = [regex]::Match($linkLog, ('(?im)^\s*([0-9A-F]+) Code Bytes at\s+\S+\s+\S+\s+{0}\s*$' -f $ov))
        if (-not $m.Success) { throw "*** BUILD FAILED: link99 listed no size for $ov" }
        $used = [Convert]::ToInt32($m.Groups[1].Value, 16)
        Write-Output ("  {0,-10} used {1,4}  free {2,4}" -f $ov, $used, (0x1000 - $used))
        if ($used -gt 0x1000) { throw "*** BUILD FAILED: $ov exceeds its 4K page" }
    }

    $exeFile = Join-Path $BuildDir "R99.EXE"
    $exeSize = (Get-Item -LiteralPath $exeFile).Length

    Write-Output ""
    Write-Output ("build\R99.EXE = {0} bytes (0x{1:X})" -f $exeSize, $exeSize)

    if (-not (Test-Path -LiteralPath $DeployDir -PathType Container)) {
        throw "*** BUILD FAILED: deploy directory does not exist: $DeployDir"
    }

    $deployFile = Join-Path $DeployDir "R99.EXE"
    Copy-Item -LiteralPath $exeFile -Destination $deployFile -Force

    $deploySize = (Get-Item -LiteralPath $deployFile).Length
    if ($deploySize -ne $exeSize) {
        throw "*** BUILD FAILED: deployed R99.EXE size does not match build output"
    }

    Write-Output ""
    Write-Output "================================================"
    Write-Output "R99.EXE BUILD SUCCESSFUL"
    Write-Output "================================================"
    Write-Output ("Built:    {0} bytes  {1}" -f $exeSize, $exeFile)
    Write-Output ("Deployed: {0} bytes  {1}" -f $deploySize, $deployFile)
    Write-Output "An old R99.COM on the SBC would be run in place of R99.EXE: ERA it."
    Write-Output ""
}
finally {
    Pop-Location
}