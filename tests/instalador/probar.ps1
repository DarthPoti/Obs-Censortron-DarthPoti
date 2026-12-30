# Censortron by DarthPoti - prueba del instalador en Windows (CI). Copyright (C) 2026 DarthPoti. GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$raiz = (Get-Location).Path
$w = Join-Path $raiz 'prueba'; New-Item -ItemType Directory -Force $w | Out-Null
$informe = Join-Path $w 'resultado.txt'
$fallos = 0
function Nota($t) { Write-Host $t; Add-Content $informe $t }
function Comprobar($ok, $texto) {
  if ($ok) { Nota "OK    $texto" } else { Nota "FALLO $texto"; $script:fallos++ }
}

# --- 1) paquete real: la última versión publicada de Censortron (estructura PKG de siempre)
gh release download -R DarthPoti/Obs-Censortron-DarthPoti -p '*windows-x64.zip' -D $w --clobber
$zip = Get-ChildItem $w -Filter '*windows-x64.zip' | Select-Object -First 1
Expand-Archive $zip.FullName -DestinationPath "$w\pkg" -Force
$pkg = (Get-ChildItem "$w\pkg" -Directory | Select-Object -First 1).FullName
Nota "Paquete: $($zip.Name)"

# --- 2) compilar el instalador nuevo
$nsis = (Get-Command makensis -ErrorAction SilentlyContinue).Source
if (-not $nsis) { $nsis = 'C:\Program Files (x86)\NSIS\makensis.exe' }
if (-not (Test-Path $nsis)) { choco install nsis -y --no-progress | Out-Null; $nsis = 'C:\Program Files (x86)\NSIS\makensis.exe' }
$exe = "$w\instalador.exe"
& $nsis "-V2" "-DVERSION=9.9.9" "-DVIVERSION=9.9.9" "-DPKG=$pkg" "-DOUTFILE=$exe" "$raiz\installer\censortron.nsi"
if ($LASTEXITCODE -ne 0) { throw 'makensis falló' }

# --- 3) OBS 32 y 33 reales (zips oficiales)
function BajarOBS($mayor) {
  $tag = (gh release list -R obsproject/obs-studio --limit 80 --json tagName,isPrerelease | ConvertFrom-Json |
          Where-Object { -not $_.isPrerelease -and $_.tagName -like "$mayor.*" } | Select-Object -First 1).tagName
  $assets = (gh release view $tag -R obsproject/obs-studio --json assets | ConvertFrom-Json).assets |
            Where-Object { $_.name -like '*Windows*.zip' -and $_.name -notlike '*PDB*' -and $_.name -notlike '*arm64*' }
  $a = $assets | Select-Object -First 1
  gh release download $tag -R obsproject/obs-studio -p $a.name -D $w --clobber
  $dest = "$w\obs$mayor"
  Expand-Archive "$w\$($a.name)" -DestinationPath $dest -Force
  $obs = (Get-ChildItem $dest -Recurse -Filter obs64.exe | Select-Object -First 1).Directory.Parent.Parent.FullName
  Nota "OBS $mayor = $tag ($($a.name)) en $obs"
  return $obs
}
$obs32 = BajarOBS 32
$obs33 = BajarOBS 33

$pd = Join-Path $env:ProgramData 'obs-studio\plugins\censortron'
$clave = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Censortron'
$clave32 = 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Censortron'

function OBSRegistro($dir) {
  New-Item -Force 'HKLM:\SOFTWARE\OBS Studio' | Out-Null
  Set-ItemProperty 'HKLM:\SOFTWARE\OBS Studio' -Name '(default)' -Value $dir
}
function CopiaVieja($dir) {
  # como dejaban las cosas los instaladores antiguos: Censortron + Clipatron + Vosk compartida
  New-Item -ItemType Directory -Force "$dir\obs-plugins\64bit", "$dir\data\obs-plugins\censortron" | Out-Null
  foreach ($f in 'censortron.dll','clipatron.dll','libvosk.dll') { Set-Content "$dir\obs-plugins\64bit\$f" 'viejo' }
  Set-Content "$dir\data\obs-plugins\censortron\viejo.ini" 'viejo'
  New-Item -Force $clave32 | Out-Null; Set-ItemProperty $clave32 -Name DisplayName -Value 'Censortron viejo'
}
function Instalar($opciones) {
  $p = Start-Process $exe -ArgumentList $opciones -Wait -PassThru
  Nota "instalador $opciones -> código $($p.ExitCode)"
}
function Desinstalar($dir) {
  $p = Start-Process "$dir\desinstalar-censortron.exe" -ArgumentList '/S' -Wait -PassThru
  for ($i = 0; $i -lt 60 -and (Test-Path "$dir\censortron.dll"); $i++) { Start-Sleep 1 }
  Start-Sleep 3
}

Nota "`n== A) OBS 33 normal, encima de una instalación antigua"
OBSRegistro $obs33; CopiaVieja $obs33
Instalar '/S'
Comprobar (Test-Path "$pd\censortron.dll") 'módulo en la ruta nueva (ProgramData\...\censortron\censortron.dll)'
Comprobar (Test-Path "$pd\libvosk.dll") 'libvosk.dll propia junto al módulo'
Comprobar (Test-Path "$pd\data\locale") 'datos en ...\censortron\data'
Comprobar (-not (Test-Path "$pd\bin")) 'sin copia bin\64bit (OBS 33 no la necesita)'
Comprobar (-not (Test-Path "$obs33\obs-plugins\64bit\censortron.dll")) 'copia antigua de censortron.dll borrada'
Comprobar (-not (Test-Path "$obs33\data\obs-plugins\censortron")) 'datos antiguos borrados'
Comprobar (Test-Path "$obs33\obs-plugins\64bit\libvosk.dll") 'libvosk.dll antigua se queda (Clipatron antiguo la usa)'
Comprobar (Test-Path "$obs33\obs-plugins\64bit\clipatron.dll") 'Clipatron antiguo intacto'
Comprobar (-not (Test-Path $clave32)) 'entrada vieja de Programas (32 bits) quitada'
Comprobar (Test-Path $clave) 'entrada nueva de Programas'
$ini = Get-Content "$pd\codepoti-instalacion.ini" -Raw; Nota $ini
Comprobar ($ini -match 'obs_mayor=33') 'detecta OBS 33'

Nota "`n== B) Desinstalar"
Desinstalar $pd
Comprobar (-not (Test-Path $pd)) 'carpeta del plugin borrada'
Comprobar (-not (Test-Path $clave)) 'entrada de Programas borrada'

Nota "`n== C) OBS 32 normal"
OBSRegistro $obs32
Instalar '/S'
Comprobar (Test-Path "$pd\censortron.dll") 'ruta nueva (para cuando actualice a OBS 33/34)'
Comprobar (Test-Path "$pd\bin\64bit\censortron.dll") 'copia bin\64bit (la que carga OBS 32)'
Comprobar (Test-Path "$pd\bin\64bit\libvosk.dll") 'libvosk.dll también en bin\64bit'
Comprobar ((Get-Content "$pd\codepoti-instalacion.ini" -Raw) -match 'obs_mayor=32') 'detecta OBS 32'

Nota "`n== D) Actualiza a OBS 33 y vuelve a instalar (siguiente versión del plugin)"
OBSRegistro $obs33
Instalar '/S'
Comprobar (-not (Test-Path "$pd\bin")) 'quita la copia bin\64bit sobrante'
Comprobar (Test-Path "$pd\censortron.dll") 'sigue en la ruta nueva'
Desinstalar $pd

Nota "`n== E) OBS 32 portátil"
CopiaVieja $obs32
Instalar "/S /PORTATIL=$obs32"
Comprobar (Test-Path "$obs32\plugins\censortron\censortron.dll") 'ruta nueva del portátil (<OBS>\plugins\censortron)'
Comprobar (Test-Path "$obs32\obs-plugins\64bit\censortron.dll") 'copia en obs-plugins\64bit (la que carga OBS 32 portátil)'
Comprobar ((Get-Content "$obs32\obs-plugins\64bit\censortron.dll" -Raw) -notmatch 'viejo') 'la copia antigua se ha sustituido por la nueva'
Comprobar (-not (Test-Path "$pd\censortron.dll")) 'no toca ProgramData en modo portátil'
Desinstalar "$obs32\plugins\censortron"
Comprobar (-not (Test-Path "$obs32\plugins\censortron")) 'desinstalar portátil: carpeta nueva borrada'
Comprobar (-not (Test-Path "$obs32\obs-plugins\64bit\censortron.dll")) 'desinstalar portátil: copia obs-plugins borrada'
Comprobar (Test-Path "$obs32\obs-plugins\64bit\clipatron.dll") 'desinstalar portátil: Clipatron intacto'

Nota "`n== F) OBS 33 portátil"
Instalar "/S /PORTATIL=$obs33"
Comprobar (Test-Path "$obs33\plugins\censortron\censortron.dll") 'ruta nueva del portátil'
Comprobar (-not (Test-Path "$obs33\obs-plugins\64bit\censortron.dll")) 'sin copia antigua en OBS 33 portátil'


Nota "`n== G) (informativo) Abrir OBS de verdad y mirar su registro"
# Censortron instalado para OBS 32 (ruta nueva + copia bin\64bit). OBS 33 debe cargar la nueva y saltarse la otra;
# OBS 32 debe cargar la de bin\64bit. Sin GPU OBS puede no arrancar: esto no cuenta como fallo.
OBSRegistro $obs32
Instalar '/S'
$cfg = Join-Path $env:APPDATA 'obs-studio'
New-Item -ItemType Directory -Force $cfg | Out-Null
foreach ($f in 'global.ini','user.ini') { Set-Content (Join-Path $cfg $f) "[General]`r`nFirstRun=false`r`nEnableAutoUpdates=false`r`n" }
function AbrirOBS($dir, $nombre) {
  $logs = Join-Path $cfg 'logs'
  if (Test-Path $logs) { Remove-Item "$logs\*" -Force -ErrorAction SilentlyContinue }
  # sin aviso de «cierre inesperado» (el OBS anterior se cerró a la fuerza)
  Remove-Item (Join-Path $cfg '.sentinel') -Recurse -Force -ErrorAction SilentlyContinue
  $p = Start-Process "$dir\bin\64bit\obs64.exe" -WorkingDirectory "$dir\bin\64bit" -ArgumentList '--disable-updater','--disable-shutdown-check','--minimize-to-tray' -PassThru
  Start-Sleep 45
  $null = $p.CloseMainWindow(); Start-Sleep 5
  Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
  Start-Sleep 2
  $log = Get-ChildItem $logs -Filter *.txt -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
  if (-not $log) { Nota "$nombre : sin registro (OBS no llegó a arrancar en este equipo sin GPU)"; return }
  Copy-Item $log.FullName (Join-Path $w "registro-$nombre.txt")
  $lineas = Select-String -Path $log.FullName -Pattern 'censortron' -SimpleMatch | ForEach-Object { $_.Line }
  Nota "$nombre : líneas con censortron en el registro:"
  $lineas | ForEach-Object { Nota "   $_" }
}
try { AbrirOBS $obs32 'obs32' } catch { Nota "obs32: $_" }
try { AbrirOBS $obs33 'obs33' } catch { Nota "obs33: $_" }

Nota "`nFallos: $fallos"
if ($fallos -gt 0) { exit 1 }
