param(
    [int]$PreferredPort = 8770,
    [switch]$NoBrowser
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$VenvPython = Join-Path $Root '.venv\Scripts\python.exe'
$Requirements = Join-Path $Root 'central\requirements.txt'

function Find-SystemPython {
    $python = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($python) { return $python.Source }
    $py = Get-Command py.exe -ErrorAction SilentlyContinue
    if ($py) { return $py.Source }
    throw 'No se encontró Python 3.12 o superior. Instalalo y ejecutá nuevamente este script.'
}

if (-not (Test-Path -LiteralPath $VenvPython)) {
    $SystemPython = Find-SystemPython
    Write-Host 'Creando entorno virtual...'
    if ([IO.Path]::GetFileName($SystemPython) -ieq 'py.exe') {
        & $SystemPython -3 -m venv (Join-Path $Root '.venv')
    } else {
        & $SystemPython -m venv (Join-Path $Root '.venv')
    }
}

& $VenvPython -c 'import fastapi, uvicorn, serial' 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Host 'Instalando dependencias de la central...'
    & $VenvPython -m pip install -r $Requirements
    if ($LASTEXITCODE -ne 0) { throw 'No se pudieron instalar las dependencias.' }
}

function Test-PortAvailable([int]$Port) {
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, $Port)
    try { $listener.Start(); return $true } catch { return $false } finally { $listener.Stop() }
}

$Port = $PreferredPort
while ($Port -le ($PreferredPort + 20) -and -not (Test-PortAvailable $Port)) { $Port++ }
if ($Port -gt ($PreferredPort + 20)) { throw 'No se encontró un puerto libre para la central.' }

$env:DOMINATION_DATA = Join-Path $Root 'central\data'
$Url = "http://127.0.0.1:$Port"
Write-Host "Iniciando Domination Central en $Url"

$Server = Start-Process -FilePath $VenvPython `
    -ArgumentList @('-m', 'uvicorn', 'central.app:app', '--host', '127.0.0.1', '--port', $Port) `
    -WorkingDirectory $Root -NoNewWindow -PassThru

try {
    $ready = $false
    for ($attempt = 0; $attempt -lt 30; $attempt++) {
        Start-Sleep -Milliseconds 200
        try {
            $response = Invoke-WebRequest -UseBasicParsing -Uri "$Url/api/state" -TimeoutSec 1
            if ($response.StatusCode -eq 200) { $ready = $true; break }
        } catch { }
    }
    if (-not $ready) { throw 'La central no respondió durante el arranque.' }
    if (-not $NoBrowser) { Start-Process $Url }
    Write-Host 'Central activa. Cerrá esta ventana o presioná Ctrl+C para detenerla.'
    Wait-Process -Id $Server.Id
} finally {
    if ($Server -and -not $Server.HasExited) { Stop-Process -Id $Server.Id -Force }
}
