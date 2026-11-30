[CmdletBinding()]
param(
    [string]$Prefix = "$env:LOCALAPPDATA\Programs\imgrestore"
)
$ErrorActionPreference = "Stop"
$Bin = Join-Path $Prefix "bin"
$Executable = Join-Path $Bin "imgrestore.exe"

if (Test-Path $Executable) {
    Remove-Item -LiteralPath $Executable -Force
    Write-Host "Eliminado: $Executable"
} else {
    Write-Host "imgrestore no está instalado en $Executable"
}

$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
if ($userPath) {
    $parts = @($userPath -split ';' | Where-Object {
        $_ -and $_.TrimEnd('\') -ne $Bin.TrimEnd('\')
    })
    [Environment]::SetEnvironmentVariable("Path", ($parts -join ';'), "User")
}
Write-Host "La carpeta se retiró del PATH del usuario."
Write-Host "No se eliminaron vcpkg, OpenCV, Meson, compiladores ni archivos fuente."
