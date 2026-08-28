$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repoRoot

$failures = [System.Collections.Generic.List[string]]::new()

function Add-Failure([string]$message) {
    $failures.Add($message)
    Write-Host "[FAIL] $message" -ForegroundColor Red
}

function Get-SourceFiles {
    Get-ChildItem -LiteralPath $repoRoot -Recurse -File |
        Where-Object {
            $_.Extension -in @('.cpp', '.hpp', '.h') -and
            $_.FullName -notmatch '\\(x64|dependencies|humaim|\.git)\\'
        }
}

function Assert-NoSourceMatch([string]$label, [string]$pattern, $files) {
    $paths = @($files | ForEach-Object { $_.FullName })
    if ($paths.Count -eq 0) {
        Add-Failure "${label}: no source files selected"
        return
    }
    $matches = @(Select-String -LiteralPath $paths -Pattern $pattern -AllMatches -ErrorAction SilentlyContinue)
    if ($matches.Count -ne 0) {
        Add-Failure "${label}: $($matches.Count) match(es)"
        $matches | Select-Object -First 5 | ForEach-Object {
            Write-Host "  $($_.Path):$($_.LineNumber): $($_.Line.Trim())"
        }
    }
    else {
        Write-Host "[PASS] $label"
    }
}

Write-Host "[APP] architecture verification root=$repoRoot"

& git diff --check
if ($LASTEXITCODE -ne 0) {
    Add-Failure 'git diff --check'
}
else {
    Write-Host '[PASS] git diff --check'
}

$sourceFiles = @(Get-SourceFiles)
$upperLayerFiles = @($sourceFiles | Where-Object {
    $_.FullName -notmatch '\\cheatfile\\(memory|input)\\' -and
    $_.FullName -notmatch '\\util\\vmmdll\\'
})
$memoryBackendFiles = @($sourceFiles | Where-Object {
    $_.FullName -match '\\cheatfile\\memory\\' -or
    $_.FullName -match '\\util\\vmmdll\\'
})
$inputBackendFiles = @($sourceFiles | Where-Object {
    $_.FullName -match '\\cheatfile\\input\\'
})
$productionFiles = @($sourceFiles | Where-Object {
    $_.FullName -notmatch '\\(tests?|test)\\' -and
    $_.Name -notmatch '(^|_)tests?\.(cpp|hpp|h)$'
})
$nonInputFiles = @($sourceFiles | Where-Object {
    $_.FullName -notmatch '\\cheatfile\\input\\'
})

Assert-NoSourceMatch 'GLOBAL_MEMORY_DEPENDENCIES' `
    'globalInput|initializeGlobalInput|shutdownGlobalInput|globalMemory|_DMAA\s+dma|extern\s+.*IMemoryReader' $upperLayerFiles
Assert-NoSourceMatch 'GLOBAL_INPUT_DEPENDENCIES' `
    'globalInput|initializeGlobalInput|shutdownGlobalInput|global\s+InputManager' $upperLayerFiles
Assert-NoSourceMatch 'GLOBAL_GAME_STATE_DEPENDENCIES' `
    'applicationRunning|allplayer|UWorldf|UWorld2f|UWorld3f|GameStatef|playerStatePointer|pawnPointer|rootComponentPointer|squadComponentPointer|healthComponentPointer|relativeLocation\s*\[\s*[A-Za-z_][A-Za-z0-9_]*\s*\]|playerName\s*\[\s*[A-Za-z_][A-Za-z0-9_]*\s*\]|drawed\s*\[\s*[A-Za-z_][A-Za-z0-9_]*\s*\]|inline\s+.*(screenWidth|screenHeight|screenCenterX|screenCenterY|tempMatrix)' $upperLayerFiles
Assert-NoSourceMatch 'OUTSIDE_BACKEND_VMMDLL_CALLS' `
    'VMMDLL_|VMM_HANDLE|VMMDLL_SCATTER_HANDLE' $upperLayerFiles
Assert-NoSourceMatch 'OUTSIDE_TRANSPORT_SERIAL_CALLS' `
    'CreateFile\s*\(|WriteFile\s*\(|ReadFile\s*\(|DCB\b|COMMTIMEOUTS\b' $nonInputFiles
Assert-NoSourceMatch 'DETACHED_PRODUCTION_THREADS' `
    '\.detach\s*\(' $productionFiles

$msbuild = (Get-Command msbuild.exe -ErrorAction SilentlyContinue).Source
if ([string]::IsNullOrWhiteSpace($msbuild)) {
    $candidate = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe'
    if (Test-Path -LiteralPath $candidate) {
        $msbuild = $candidate
    }
}
if ([string]::IsNullOrWhiteSpace($msbuild) -or -not (Test-Path -LiteralPath $msbuild)) {
    Add-Failure 'MSBuild was not found'
}
else {
    & $msbuild (Join-Path $repoRoot 'tmzthegod.sln') /m /p:Configuration=Release /p:Platform=x64 /v:minimal
    if ($LASTEXITCODE -ne 0) {
        Add-Failure 'Release x64 solution build'
    }
    else {
        Write-Host '[PASS] Release x64 solution build'
    }
}

$testExe = Join-Path $repoRoot 'x64\Release\thefast-tests.exe'
if (Test-Path -LiteralPath $testExe) {
    foreach ($command in @('input-tests', 'memory-tests', 'runtime-tests', 'all-tests')) {
        & $testExe $command
        if ($LASTEXITCODE -ne 0) {
            Add-Failure "thefast-tests.exe $command"
        }
        else {
            Write-Host "[PASS] thefast-tests.exe $command"
        }
    }
}
else {
    Add-Failure 'thefast-tests.exe was not produced'
}

if ($failures.Count -ne 0) {
    Write-Host "[FAIL] architecture verification failed: $($failures.Count) issue(s)" -ForegroundColor Red
    exit 1
}

Write-Host 'GLOBAL_MEMORY_DEPENDENCIES=0'
Write-Host 'GLOBAL_INPUT_DEPENDENCIES=0'
Write-Host 'GLOBAL_GAME_STATE_DEPENDENCIES=0'
Write-Host 'OUTSIDE_BACKEND_VMMDLL_CALLS=0'
Write-Host 'OUTSIDE_TRANSPORT_SERIAL_CALLS=0'
Write-Host 'DETACHED_PRODUCTION_THREADS=0'
Write-Host 'SNAPSHOT_REPLAY=PASS (covered by all-tests)'
Write-Host 'DETERMINISTIC_REPLAY=PASS (covered by all-tests)'
Write-Host '[PASS] architecture verification complete'
