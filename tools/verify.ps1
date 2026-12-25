# Vérification complète de DecaTrack, sortie résumée (quelques lignes au lieu de milliers).
#   powershell -File tools/verify.ps1          build Debug, ctest, build Release, empreintes [reference] en Release
#   powershell -File tools/verify.ps1 -Quick   build Debug et ctest seulement
# Code de sortie : 0 si tout passe, 1 sinon. À lancer depuis n'importe quel dossier.
# Le premier build JUCE est long : le lancer en arrière-plan.

param([switch]$Quick)

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$failed = $false
$report = New-Object System.Collections.Generic.List[string]

function Invoke-Step ([string]$name, [scriptblock]$command)
{
    $start = Get-Date
    $lines = & $command 2>&1 | ForEach-Object { "$_" }
    $seconds = [int]((Get-Date) - $start).TotalSeconds
    return @{ Lines = $lines; Code = $LASTEXITCODE; Seconds = $seconds; Name = $name }
}

function Add-Build ($result)
{
    $errors = @($result.Lines | Where-Object { $_ -match ': (fatal )?error ' -or $_ -match 'error MSB' } | Select-Object -Unique)
    $warnings = @($result.Lines | Where-Object { $_ -match ': warning ' } | Select-Object -Unique)

    if ($result.Code -ne 0 -or $errors.Count -gt 0)
    {
        $script:failed = $true
        $script:report.Add("ECHEC $($result.Name) ($($result.Seconds) s) : $($errors.Count) erreur(s)")
        $errors | Select-Object -First 25 | ForEach-Object { $script:report.Add("  $_") }
        if ($errors.Count -eq 0) { $result.Lines | Select-Object -Last 15 | ForEach-Object { $script:report.Add("  $_") } }
        return $false
    }

    $script:report.Add("OK    $($result.Name) ($($result.Seconds) s), $($warnings.Count) avertissement(s)")
    $warnings | Select-Object -First 10 | ForEach-Object { $script:report.Add("  $_") }
    return $true
}

# ---- Debug -------------------------------------------------------------------------------------
$debugBuild = Invoke-Step 'build Debug' { cmake --build --preset debug --parallel }

if (Add-Build $debugBuild)
{
    $tests = Invoke-Step 'ctest Debug' { ctest --preset debug }
    $summary = $tests.Lines | Where-Object { $_ -match 'tests passed' } | Select-Object -Last 1
    $failedTests = @($tests.Lines | Where-Object { $_ -match '^\s+\d+ - .+\(Failed|\(SEGFAULT|\(Timeout|\(Exception' })

    if ($tests.Code -ne 0 -or $failedTests.Count -gt 0)
    {
        $failed = $true
        $report.Add("ECHEC ctest Debug ($($tests.Seconds) s) : $summary")
        $failedTests | ForEach-Object { $report.Add("  $($_.Trim())") }
        $report.Add("  Détail : build/tests/Debug/decatrack_core_tests.exe ""<nom du test>""")
    }
    else
    {
        $report.Add("OK    ctest Debug ($($tests.Seconds) s) : $summary")
    }
}

# ---- Release et empreintes ---------------------------------------------------------------------
if (-not $Quick)
{
    $releaseBuild = Invoke-Step 'build Release' { cmake --build --preset release --parallel }

    if (Add-Build $releaseBuild)
    {
        $reference = Invoke-Step 'empreintes Release' { & "$root/build/tests/Release/decatrack_core_tests.exe" '[reference]' }
        $last = $reference.Lines | Where-Object { $_ -match 'passed|failed' } | Select-Object -Last 1

        if ($reference.Code -ne 0)
        {
            $failed = $true
            $report.Add("ECHEC empreintes [reference] en Release : $last")
            $reference.Lines | Where-Object { $_ -match 'FAILED|with expansion|==' } | Select-Object -First 20 | ForEach-Object { $report.Add("  $_") }
        }
        else
        {
            $report.Add("OK    empreintes [reference] en Release : $last")
        }
    }
}

# ---- Fichiers trop longs -----------------------------------------------------------------------
$long = Get-ChildItem -Recurse -Include *.h, *.cpp -Path core, plugin, ui, tests, tools -ErrorAction SilentlyContinue |
    ForEach-Object { $n = @(Get-Content $_.FullName).Count; if ($n -gt 300) { "$($_.FullName.Substring($root.Length + 1)) ($n)" } }

if ($long) { $report.Add("NOTE  fichiers de plus de 300 lignes : " + ($long -join ', ')) }

$report | ForEach-Object { Write-Output $_ }
Write-Output ($(if ($failed) { 'RESULTAT : ECHEC' } else { 'RESULTAT : OK' }))
exit ([int]$failed)
