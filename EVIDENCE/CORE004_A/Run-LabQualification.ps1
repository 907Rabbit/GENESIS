param(
    [Parameter(Mandatory)][string]$RunDirectory,
    [string]$Project = 'G:\GENESIS\ENGINE\Unreal\GenesisBenchmark\GenesisBenchmark.uproject',
    [string]$Engine = 'G:\EpicGames\UE_5.8',
    [string]$PackagedExe,
    [switch]$NullRHI
)
$ErrorActionPreference = 'Stop'
if ((Get-PSDrive C).Free -lt 15GB) { throw 'C: is below the protected 15 GiB floor.' }
if ($PackagedExe -and $NullRHI) { throw 'Run the package qualification on D3D12.' }
$env:TEMP = 'G:\tmp'
$env:TMP = 'G:\tmp'
${env:UE-LocalDataCachePath} = 'G:\GENESIS_CACHE\DDC'
$run = (New-Item -ItemType Directory -Path $RunDirectory).FullName
$switches = @('-game', '-unattended', '-nosplash', '-NoSound', '-stdout', '-FullStdOutLogOutput',
    '-DDC=NoZenLocalFallback', "-UserDir=`"$run\UserData`"", "-abslog=`"$run\runtime.log`"", "-GenesisLabEvidence=`"$run`"")
if ($NullRHI) { $switches += '-nullrhi' }
else { $switches += @('-d3d12', '-windowed', '-ResX=1280', '-ResY=720', '-ForceRes', '-GN001Graphite') }
if ($PackagedExe) { $exe = (Resolve-Path -LiteralPath $PackagedExe).Path }
else {
    $exe = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $switches = @("`"$((Resolve-Path -LiteralPath $Project).Path)`"", '/Engine/Maps/Entry') + $switches
}
$start = [DateTime]::UtcNow
$proc = Start-Process -FilePath $exe -ArgumentList $switches -PassThru -Wait
[pscustomobject]@{
    executable = $exe
    executable_sha256 = (Get-FileHash -LiteralPath $exe).Hash
    arguments = $switches
    exit_code = $proc.ExitCode
    started_utc = $start.ToString('o')
    ended_utc = [DateTime]::UtcNow.ToString('o')
    c_free_bytes = (Get-PSDrive C).Free
    g_free_bytes = (Get-PSDrive G).Free
} | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath "$run\execution.json"
$results = Get-Content -LiteralPath "$run\gameplay-results.txt"
$results
if ($proc.ExitCode -ne 0 -or $results[-1] -ne 'QUALIFICATION PASS') { exit 1 }
