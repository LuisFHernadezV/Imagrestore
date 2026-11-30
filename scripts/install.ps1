# Construye solo imgrestore en Windows (MSVC + vcpkg) y agrega su bin a PATH.
[CmdletBinding()]
param(
    [string]$Prefix = "$env:LOCALAPPDATA\Programs\imgrestore",
    [string]$BuildDir = "build-runtime",
    [string]$VcpkgRoot = $(if ($env:VCPKG_ROOT) { $env:VCPKG_ROOT } else { "$env:LOCALAPPDATA\vcpkg" }),
    [switch]$NoInstallDeps,
    [switch]$Cuda
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (-not [IO.Path]::IsPathRooted($BuildDir)) { $BuildDir = Join-Path $Root $BuildDir }

function Find-Command([string]$Name) {
    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    return $null
}
function Refresh-UserScriptsPath {
    if (-not (Find-Command "py")) { return }
    $userBase = (& py -c "import site; print(site.USER_BASE)").Trim()
    foreach ($candidate in @((Join-Path $userBase "Scripts"), $userBase)) {
        if ((Test-Path $candidate) -and (($env:Path -split ';') -notcontains $candidate)) {
            $env:Path = "$candidate;$env:Path"
        }
    }
}

if (-not (Find-Command "cl")) {
    throw @"
Este instalador requiere MSVC en una Developer PowerShell.
Abre 'Developer PowerShell for VS 2022' y ejecuta de nuevo el script.
Un ejecutable compilado con MinGW es posible, pero necesita un OpenCV construido
para MinGW; no se deben mezclar bibliotecas MSVC y MinGW.
"@
}
if (-not (Find-Command "py")) {
    throw "Se requiere Python 3 para Meson. Instálalo desde python.org o con: winget install Python.Python.3.13"
}
Refresh-UserScriptsPath
$missingTools = @("meson", "ninja", "cmake") | Where-Object { -not (Find-Command $_) }
if ($missingTools.Count -gt 0) {
    if ($NoInstallDeps) { throw "Faltan herramientas: $($missingTools -join ', ')" }
    Write-Host "Instalando Meson, Ninja y CMake en el perfil del usuario..."
    & py -m pip install --user "meson>=1.1" ninja cmake
    if ($LASTEXITCODE -ne 0) { throw "pip no pudo instalar las herramientas de build" }
    Refresh-UserScriptsPath
}
foreach ($tool in @("meson", "ninja", "cmake")) {
    if (-not (Find-Command $tool)) { throw "$tool no quedó disponible en PATH" }
}

$vcpkg = Join-Path $VcpkgRoot "vcpkg.exe"
if (-not (Test-Path $vcpkg)) {
    if ($NoInstallDeps) { throw "No existe vcpkg: $vcpkg" }
    $git = Find-Command "git"
    if (-not $git) {
        throw @"
OpenCV C++ se instala mediante vcpkg, pero falta Git.
Instala Git (`winget install Git.Git`), abre otra Developer PowerShell y repite.
"@
    }
    if (Test-Path $VcpkgRoot) {
        throw "La ruta $VcpkgRoot existe pero no contiene vcpkg.exe; revísala o usa -VcpkgRoot."
    }
    & $git clone --depth 1 https://github.com/microsoft/vcpkg.git $VcpkgRoot
    if ($LASTEXITCODE -ne 0) { throw "No se pudo clonar el repositorio oficial de vcpkg" }
    & (Join-Path $VcpkgRoot "bootstrap-vcpkg.bat") -disableMetrics
    if ($LASTEXITCODE -ne 0) { throw "No se pudo preparar vcpkg" }
}

$triplet = "x64-windows-static"
$opencvPrefix = Join-Path $VcpkgRoot "installed\$triplet"
if (-not (Test-Path (Join-Path $opencvPrefix "share\opencv4\OpenCVConfig.cmake"))) {
    if ($NoInstallDeps) { throw "Falta OpenCV estático para $triplet en vcpkg" }
    Write-Host "Compilando OpenCV estático con vcpkg; esta operación puede tardar..."
    & $vcpkg install "opencv4:$triplet" --disable-metrics
    if ($LASTEXITCODE -ne 0) { throw "vcpkg no pudo instalar OpenCV" }
}

$cudaOption = if ($Cuda) { "enabled" } else { "disabled" }
$setup = @(
    "setup", $BuildDir, $Root,
    "--prefix", $Prefix,
    "--buildtype", "release",
    "-Dopenmp=disabled",
    "-Dcuda=$cudaOption",
    "-Dcmake_prefix_path=$opencvPrefix",
    "-Db_vscrt=mt"
)
if (Test-Path (Join-Path $BuildDir "meson-info\intro-buildoptions.json")) {
    $setup = @("setup", "--reconfigure", $BuildDir, $Root) + $setup[3..($setup.Count - 1)]
}
& meson @setup
if ($LASTEXITCODE -ne 0) { throw "Meson no pudo configurar el proyecto" }
& meson compile -C $BuildDir
if ($LASTEXITCODE -ne 0) { throw "No se pudo compilar imgrestore" }
& meson install -C $BuildDir --tags runtime --no-rebuild
if ($LASTEXITCODE -ne 0) { throw "No se pudo instalar imgrestore" }

$bin = Join-Path $Prefix "bin"
$exe = Join-Path $bin "imgrestore.exe"
if (-not (Test-Path $exe)) { throw "No se encontró el ejecutable instalado: $exe" }
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
$parts = @($userPath -split ';' | Where-Object { $_ })
if ($parts -notcontains $bin) {
    [Environment]::SetEnvironmentVariable("Path", (($bin) + ";" + $userPath).TrimEnd(';'), "User")
}
if (($env:Path -split ';') -notcontains $bin) { $env:Path = "$bin;$env:Path" }
& $exe --list-capabilities
Write-Host "Instalación terminada: $exe"
Write-Host "Abre una terminal nueva y ejecuta 'imgrestore' desde cualquier directorio."
