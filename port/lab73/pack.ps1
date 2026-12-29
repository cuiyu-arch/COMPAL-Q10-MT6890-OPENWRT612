$ErrorActionPreference='Stop'
Set-Location (Join-Path $PSScriptRoot '../..')
$o='out/lab73'
foreach($kind in 'p20','p16'){
    $dir=if($kind -eq 'p20'){'boot'}else{'boot-p16'}
    python scripts/pack_p12_boot.py --dtb "out/lab59/$kind-fdt.dtb" --output-dir "$o/$dir" --candidate-name boot.img --kernel-dir $o --nfi-status okay > "$o/$dir-pack.log"
    if($LASTEXITCODE){throw "boot failed $kind"}
}
foreach($pair in @{'rootfs'='rootfs.ubi';'boot'='boot/boot.img';'p16boot'='boot-p16/boot.img'}.GetEnumerator()){
   $hash=(Get-FileHash -LiteralPath "$o/$($pair.Value)").Hash.ToLowerInvariant()
   $path="port/lab73/$($pair.Key).sha256"
   if((Test-Path $path) -and (Get-Content $path -Raw).Trim() -cne $hash){throw "Existing pin mismatch $path"}
   Set-Content -LiteralPath $path -Encoding ascii -Value $hash
   Write-Output "$($pair.Key) $hash"
}
