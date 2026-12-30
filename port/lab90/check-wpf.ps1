$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
Add-Type -AssemblyName PresentationFramework
$app=[Reflection.Assembly]::LoadFile((Resolve-Path 'out/q10pack/Q10Pack-P20-Lab90-Direct37-Dock.exe').Path)
$ty=$app.GetType('MainWindow',$true)
$main=[Activator]::CreateInstance($ty)
$flags=[Reflection.BindingFlags]'NonPublic,Instance'
$versions=$ty.GetField('versions',$flags).GetValue($main)
$state=$ty.GetField('state',$flags).GetValue($main)
if($versions.SelectedIndex -ne 0 -or $versions.SelectedItem.DirectUsb){throw 'unexpected default'}
foreach($idx in 0,1,2,0) {
 $versions.SelectedIndex=$idx
 $fw=$versions.SelectedItem
 if($fw.DirectUsb -ne ($idx -ne 0) -or $fw.Lab37Power -ne ($idx -eq 2)){throw 'choice failure'}
 if($idx -gt 0 -and $versions.ToolTip -ne $fw.ProfileNote){throw 'missing warning'}
 if($idx -gt 0 -and $fw.ToString() -cne @('','直供电-无干预-5V','直供电-主动申请-9V')[$idx]){throw 'incorrect label'}
 $png=Join-Path $PWD "out/lab90/preview$idx.png"
 $ty.GetMethod('Snapshot',$flags).Invoke($main,@([string]$png))
 Write-Output ('PASS '+$fw.Name+' '+$state.Text)
}
