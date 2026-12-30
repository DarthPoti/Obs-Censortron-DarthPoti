# CodePoti by DarthPoti - carga de la gama Tron publicada en OBS (CI, Windows). Copyright (C) 2026 DarthPoti. GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$w = Join-Path (Get-Location).Path 'prueba'; New-Item -ItemType Directory -Force $w | Out-Null
$informe = Join-Path $w 'resultado.txt'
$fallos = 0
function Nota($t) { Write-Host $t; Add-Content $informe $t }
function Comprobar($ok, $texto) { if ($ok) { Nota "OK    $texto" } else { Nota "FALLO $texto"; $script:fallos++ } }

# --- OBS oficial
$tag = $env:OBS_VERSION
$zip = "OBS-Studio-$tag-Windows-x64.zip"
Invoke-WebRequest "https://github.com/obsproject/obs-studio/releases/download/$tag/$zip" -OutFile "$w\$zip"
Expand-Archive "$w\$zip" -DestinationPath "$w\obs" -Force
$obs = (Get-ChildItem "$w\obs" -Recurse -Filter obs64.exe | Select-Object -First 1).Directory.Parent.Parent.FullName
# el instalador de OBS lo apunta en la vista de 32 bits del registro, y los instaladores antiguos solo miran esa
foreach ($k in 'HKLM:\SOFTWARE\OBS Studio','HKLM:\SOFTWARE\WOW6432Node\OBS Studio') {
  New-Item -Force $k | Out-Null; Set-ItemProperty $k -Name '(default)' -Value $obs
}
Nota "OBS $tag"

# --- funciones que exporta este OBS (para revisar fuera los plugins aun sin publicar)
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -find 'VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe' | Select-Object -First 1
foreach ($d in 'obs.dll','obs-frontend-api.dll') { & $vs /nologo /exports "$obs\bin\64bit\$d" | Set-Content "$w\exports-$d.txt" }

# --- instaladores publicados (la version mas nueva de cada uno, beta o estable)
$gama = 'Censortron','Movetron','Clipatron','EfectotronFX','Alertatron','TikTron','TotalChatron'
foreach ($p in $gama) {
  $repo = "DarthPoti/Obs-$p-DarthPoti"
  $rel = (gh api "repos/$repo/releases?per_page=1" | ConvertFrom-Json)[0]
  $a = $rel.assets | Where-Object { $_.name -like '*-instalador.exe' } | Select-Object -First 1
  if (-not $a) { Comprobar $false "$p $($rel.tag_name): sin instalador"; continue }
  Invoke-WebRequest $a.browser_download_url -OutFile "$w\$($a.name)"
  $r = Start-Process "$w\$($a.name)" -ArgumentList '/S' -PassThru
  $acaba = $r.WaitForExit(120000)
  if (-not $acaba) { Stop-Process -Id $r.Id -Force }
  Comprobar ($acaba -and $r.ExitCode -eq 0) "$p $($rel.tag_name): instalado"
}

foreach ($d in "$obs\obs-plugins\64bit", "$env:ProgramData\obs-studio\plugins", "$env:ProgramFiles\obs-studio\obs-plugins\64bit") {
  Get-ChildItem $d -Recurse -Filter '*tron*.dll' -ErrorAction SilentlyContinue | ForEach-Object { Nota "   en $($_.FullName)" }
}

# --- abrir OBS y leer su registro
$cfg = Join-Path $env:APPDATA 'obs-studio'; New-Item -ItemType Directory -Force $cfg | Out-Null
foreach ($f in 'global.ini','user.ini') { Set-Content (Join-Path $cfg $f) "[General]`r`nFirstRun=false`r`nEnableAutoUpdates=false`r`n" }
$o = Start-Process "$obs\bin\64bit\obs64.exe" -WorkingDirectory "$obs\bin\64bit" -ArgumentList '--disable-updater','--minimize-to-tray' -PassThru
Start-Sleep 30
Comprobar (-not $o.HasExited) 'OBS sigue abierto a los 30 s'
Stop-Process -Id $o.Id -Force -ErrorAction SilentlyContinue; Start-Sleep 2
$crash = Get-ChildItem (Join-Path $cfg 'crashes') -Filter *.txt -ErrorAction SilentlyContinue
Comprobar (-not $crash) 'sin informes de cierre inesperado'
$log = Get-ChildItem (Join-Path $cfg 'logs') -Filter *.txt | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $log) { Comprobar $false 'OBS no dejo registro'; exit 1 }
Copy-Item $log.FullName "$w\registro-obs.txt"
$l = Get-Content $log.FullName
$ini = ($l | Select-String 'Loaded Modules:' | Select-Object -Last 1).LineNumber
$cargados = if ($ini) { $l[$ini..($l.Count - 1)] -join "`n" } else { '' }
foreach ($p in $gama) { Comprobar ($cargados -match "(?i)\b$p\.dll") "$p en la lista de modulos cargados" }
$l | Select-String -Pattern 'tron' | Select-Object -First 80 | ForEach-Object { Nota "   $_" }
$l | Select-String -Pattern 'not loaded|Failed to load|failed to initialize|blocked|restricted' | ForEach-Object { Nota "   AVISO $_" }
Nota "Fallos: $fallos"
if ($fallos -gt 0) { exit 1 }
