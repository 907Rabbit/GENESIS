# Build and run CORE-004-A

The portable source archive contains the Unreal project under `GenesisBenchmark` and its embedded simulation foundation. Extract to a short path on a writable drive. The build used Unreal Engine 5.8.2, Visual Studio C++ with MSVC 14.50, and the Windows 10.0.22621 SDK.

Open the Win64 game with `Launch GENESIS.cmd` in the playable directory. The launch uses windowed 1280 × 720 D3D12. Use **Escape**, then **X** to exit. See [Controls](CONTROLS.md) for the experiment and save slot.

## Editor build and launch

```powershell
$ue = 'G:\EpicGames\UE_5.8\Engine'
$project = (Resolve-Path '.\GenesisBenchmark\GenesisBenchmark.uproject').Path
$env:TEMP = 'G:\tmp'
$env:TMP = 'G:\tmp'
${env:UE-LocalDataCachePath} = 'G:\GENESIS_CACHE\DDC'
& "$ue\Build\BatchFiles\Build.bat" GenesisBenchmarkEditor Win64 Development "-Project=$project" -WaitMutex -NoUBA -NoUBALocal
& "$ue\Binaries\Win64\UnrealEditor.exe" $project '/Engine/Maps/Entry' -game -d3d12 -windowed -ResX=1280 -ResY=720 -ForceRes -GN001Graphite -DDC=NoZenLocalFallback
```

The runtime creates the laboratory in the cooked Entry map. To reach the retained benchmark map mode with the same project, launch using the URL `/Engine/Maps/Entry?game=/Script/GenesisBenchmark.GenesisBenchmarkGameMode`.

The project enables the engine RawInput plugin. PlayStation 3 bindings live in `Config/DefaultInput.ini`. The editor command above loads those bindings from source. The Win64 package at `G:\GENESIS\PLAYABLE\CORE004_A` was staged from that same source. `Launch GENESIS.cmd` in that directory starts it. See [PS3 controller](PS3_CONTROLLER.md).

## Win64 package

```powershell
$destination = 'G:\GENESIS\PLAYABLE\CORE004_A'
& "$ue\Build\BatchFiles\Build.bat" GenesisBenchmark Win64 Development "-Project=$project" -WaitMutex -NoUBA -NoUBALocal
$env:uebp_LogFolder = 'G:\GENESIS\EVIDENCE\CORE004_A\UAT_FINAL'
& "$ue\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$project" -nop4 -unattended -platform=Win64 -clientconfig=Development -skipbuild -cook -stage -pak -archive "-archivedirectory=$destination" '-map=/Engine/Maps/Entry' -NoCompileEditor -nodebuginfo -ddc=NoZenLocalFallback '-AdditionalCookerOptions=-LocalDataCachePath=G:\GENESIS_CACHE\DDC'
```

## Run qualification

Use [Run-LabQualification.ps1](Run-LabQualification.ps1) against a fresh evidence directory. One run with `-NullRHI` exercises the production input and game mode without graphics. A second run with `-PackagedExe` pointing to the packaged game exercises the same path in D3D12 and records original screenshots and raw frame intervals. Verify the screenshots with `python -B audit_lab_images.py <run-directory>`.

The executable takes ordinary controls by default. The qualification argument routes the test slot to its evidence directory, so its malformed-save control leaves the player save alone.
