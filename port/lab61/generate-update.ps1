# Invoke the same embedded package builder used by the GUI. No device I/O.
param([ValidateSet('Lab61','Lab62','Lab63','Lab64','Lab65','Lab66','Lab67')][string]$Edition='Lab61')
$ErrorActionPreference='Stop'
$exe=Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "../../out/q10pack/Q10Pack-P20-$Edition.exe")
$app=[Reflection.Assembly]::LoadFile($exe.Path)
$firmware=$app.GetType('Firmware',$true)
if($firmware.GetField('Edition').GetRawConstantValue() -ne $Edition){throw 'Wrong EXE revision'}
$latest=$firmware.GetField('Latest').GetValue($null)
$folder=$app.GetType('Package',$true).GetMethod('Build').Invoke($null,@($null,$latest,$true))
$folder | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot "../../out/$($Edition.ToLowerInvariant())/test-update.txt")
Write-Output $folder
