$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
$o='out/lab85'
$base='out/lab84'
foreach($pair in @{'boot'='boot/boot.img';'p16boot'='boot-p16/boot.img'}.GetEnumerator()){
    $pinPath="port/lab84/$($pair.Key).sha256"
    $expected=(Get-Content -LiteralPath $pinPath -Raw).Trim()
    $image="$base/$($pair.Value)"
    if((Get-FileHash -LiteralPath $image).Hash -ne $expected){throw "Wrong Lab84 image $image"}
    New-Item -ItemType Directory -Path (Split-Path -Parent "$o/$($pair.Value)") -Force | Out-Null
    Copy-Item -LiteralPath $image -Destination "$o/$($pair.Value)"
    Copy-Item -LiteralPath $pinPath -Destination "port/lab85/$($pair.Key).sha256"
}
foreach($line in (Get-Content -LiteralPath "$o/final-check")){
    $f=$line -split '  ',2
    if($f[1] -notin 'rootfs.ubi','Lab85-LuCI.ubi' -or (Get-FileHash -LiteralPath "$o/$($f[1])").Hash -ne $f[0]){throw "Invalid hash $line"}
    Write-Output "Verified $line"
}
$hash=(Get-FileHash -LiteralPath "$o/rootfs.ubi").Hash.ToLowerInvariant()
$pin='port/lab85/rootfs.sha256'
if((Test-Path $pin) -and (Get-Content $pin -Raw).Trim() -cne $hash){throw 'Rootfs hash changed'}
Set-Content -Encoding Ascii -LiteralPath $pin -Value $hash
