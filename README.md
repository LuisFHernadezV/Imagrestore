# imgrestore

Aplicación CLI C++17 para restaurar imágenes mediante suavizado iterativo.
Usa OpenCV para leer y escribir imágenes y ofrece:

- Jacobi.
- Gauss-Seidel.
- Gauss-Seidel Red-Black.
- CPU secuencial.
- OpenMP opcional para Jacobi y Red-Black.
- CUDA opcional para Jacobi y Red-Black.

El proyecto no contiene benchmarks, análisis Python ni datasets. Cada imagen
se procesa exactamente una vez por ejecución. Opcionalmente puede anexar una
fila por imagen a un CSV con el tiempo de cómputo.

## Formatos admitidos

- PNG, JPEG, BMP y TIFF.
- Escala de grises de 8 bits.
- BGR de 8 bits.

Para evitar pérdidas adicionales se recomienda PNG.

## Instalar el comando

No existe un solo binario compatible simultáneamente con Windows, Linux y
macOS. Debe compilarse en cada sistema y arquitectura. Un compilador C++ no es
suficiente por sí solo: también hacen falta Meson, Ninja y OpenCV para C++.

### Clonar desde GitHub

```bash
git clone https://github.com/LuisFHernadezV/Imagrestore.git
cd Imagrestore
```

Si usas SSH y tienes tu llave configurada:

```bash
git clone git@github.com:LuisFHernadezV/Imagrestore.git
cd Imagrestore
```

### macOS

Instala primero Xcode Command Line Tools y Homebrew:

```bash
xcode-select --install
```

Desde la carpeta que contiene `meson.build`:

```bash
chmod +x scripts/install.sh scripts/bootstrap.sh
scripts/install.sh
```

El instalador usa Homebrew para instalar dependencias faltantes y coloca
`imgrestore` en `/usr/local/bin`. Puede pedir `sudo`.

Sin permisos administrativos:

```bash
scripts/install.sh --prefix "$HOME/.local"
```

Si lo solicita el instalador:

```bash
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.zshrc
source ~/.zshrc
```

### Ubuntu o Debian

Desde la raíz del proyecto:

```bash
chmod +x scripts/install.sh scripts/bootstrap.sh
scripts/install.sh
```

El script usa `apt` para instalar el compilador, Meson, Ninja, `pkg-config` y
OpenCV cuando sean necesarios.

Si las dependencias ya existen y no tienes permisos administrativos:

```bash
scripts/install.sh --no-install-deps --prefix "$HOME/.local"
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
source ~/.bashrc
```

En otra distribución Linux instala manualmente C++17, Meson >= 1.1, Ninja,
`pkg-config` y OpenCV C++, y después usa:

```bash
scripts/install.sh --no-install-deps
```

### Windows

Se requiere Visual Studio 2022 con **Desktop development with C++**, Python 3
y Git. Se pueden instalar con:

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
winget install Python.Python.3.13
winget install Git.Git
```

Después abre **Developer PowerShell for VS 2022**, entra en el proyecto y
ejecuta:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\install.ps1
```

El script instala Meson/Ninja/CMake, obtiene OpenCV mediante el repositorio
oficial de `vcpkg`, construye `imgrestore.exe`, lo instala en
`%LOCALAPPDATA%\Programs\imgrestore\bin` y agrega esa carpeta al `PATH` del
usuario. Abre una terminal nueva al terminar.

La instalación Windows usa CPU secuencial y desactiva OpenMP por defecto.
El script está preparado para MSVC, pero debe verificarse en una computadora
Windows porque el entorno de desarrollo actual es macOS.

## Verificar la instalación

Desde cualquier directorio:

```bash
imgrestore --version
imgrestore --list-capabilities
imgrestore --help
```

Una salida típica es:

```text
CPU: sí
OpenMP: sí
CUDA: no
```

Si el comando no aparece, abre una terminal nueva y comprueba que
`/usr/local/bin`, `$HOME/.local/bin` o la carpeta de instalación Windows esté
en `PATH`.

## Uso básico

Restaurar una imagen y crear la salida automáticamente junto a la original:

```bash
imgrestore --input "/ruta/a/foto.png"
```

Ejemplo de resultado:

```text
foto.png
foto_restored_jacobi_cpu.png
```

Elegir una salida explícita:

```bash
imgrestore \
  --input "/ruta/a/foto.png" \
  --output "/ruta/a/resultado.png"
```

El programa no reemplaza archivos existentes. Para permitirlo:

```bash
imgrestore \
  --input foto.png \
  --output resultado.png \
  --overwrite
```

En PowerShell se puede escribir en una línea:

```powershell
imgrestore --input "C:\imagenes\foto.png" --output "C:\imagenes\resultado.png"
```

## Algoritmos

Jacobi:

```bash
imgrestore -i foto.png -a jacobi -e cpu -n 40 -l 1.0
```

Gauss-Seidel:

```bash
imgrestore -i foto.png -a gauss-seidel -e cpu -n 40 -l 1.0
```

Red-Black:

```bash
imgrestore -i foto.png -a red-black -e cpu -n 40 -l 1.0
```

Opciones principales:

| Opción | Significado |
| --- | --- |
| `-i, --input PATH` | Imagen o directorio de entrada. |
| `-o, --output PATH` | Archivo o directorio de salida. |
| `-a, --algorithm NAME` | `jacobi`, `gauss-seidel` o `red-black`. |
| `-e, --execution MODE` | `cpu`, `openmp` o `cuda`. |
| `-l, --lambda VALUE` | Intensidad del suavizado, finita y no negativa. |
| `-n, --iterations N` | Número máximo de iteraciones. |
| `--stop-when-converged` | Activa parada por convergencia. |
| `--epsilon VALUE` | Tolerancia positiva de convergencia. |
| `--threads N` | Cantidad de hilos OpenMP. |
| `--recursive` | Incluye subdirectorios. |
| `--dry-run` | Muestra las rutas sin crear archivos. |
| `--log PATH` | Guarda mensajes de diagnóstico. |
| `--csv PATH` | Anexa un CSV con tiempos por imagen. |
| `--overwrite-csv` | Recrea el CSV en lugar de anexar. |
| `--overwrite` | Permite reemplazar una salida explícita. |

Valores predeterminados:

```text
algorithm    = jacobi
execution    = cpu
lambda       = 1.0
iterations   = 40
neighborhood = 4
threads      = hilos disponibles
```

## OpenMP

Comprueba primero:

```bash
imgrestore --list-capabilities
```

Si OpenMP está disponible:

```bash
imgrestore \
  --input foto.png \
  --algorithm jacobi \
  --execution openmp \
  --threads 4
```

OpenMP solo está soportado para Jacobi y Red-Black. Gauss-Seidel paralelo se
rechaza explícitamente.

## CUDA

CUDA requiere toolkit, `nvcc`, driver y GPU NVIDIA compatibles. No funciona
en la GPU de Apple Silicon.

Linux:

```bash
scripts/install.sh --cuda
imgrestore --list-capabilities
imgrestore -i foto.png -a jacobi -e cuda
```

Windows:

```powershell
.\scripts\install.ps1 -Cuda
imgrestore --input foto.png --algorithm jacobi --execution cuda
```

Si CUDA no fue compilado, el programa termina con un error; nunca sustituye
CUDA silenciosamente por CPU. La implementación CUDA necesita validarse en
una máquina con GPU NVIDIA.

## Procesar un directorio

Sin subdirectorios:

```bash
imgrestore \
  --input "/ruta/a/imagenes" \
  --output "/ruta/a/resultados"
```

Incluyendo subdirectorios:

```bash
imgrestore \
  --input "/ruta/a/imagenes" \
  --output "/ruta/a/resultados" \
  --recursive
```

Revisar las rutas sin procesar:

```bash
imgrestore --input "/ruta/a/imagenes" --recursive --dry-run
```

Las entradas se ordenan alfabéticamente. No se siguen enlaces simbólicos. Si
una imagen de un directorio es inválida, se informa el error y se continúa con
las demás.

## Construcción manual

```bash
meson setup build -Dopenmp=auto -Dcuda=disabled
meson compile -C build
build/imgrestore --list-capabilities
```

Instalar el ejecutable:

```bash
meson install -C build --tags runtime
```

Para requerir CUDA durante la configuración:

```bash
meson setup build-cuda -Dcuda=enabled
meson compile -C build-cuda
```

## Probar cambios, reinstalar y desinstalar

No necesitas desinstalar para probar cambios. Modifica el código y vuelve a
ejecutar el instalador desde la raíz del proyecto:

```bash
scripts/install.sh
```

En Windows, desde Developer PowerShell:

```powershell
.\scripts\install.ps1
```

Meson detecta qué archivos cambiaron, recompila lo necesario y reemplaza el
ejecutable instalado. Verifica la instalación desde cualquier carpeta:

```bash
imgrestore --version
imgrestore --list-capabilities
```

Si quieres una construcción nueva sin borrar la anterior:

```bash
scripts/install.sh --build-dir build-runtime-nuevo
```

Para desinstalar la instalación predeterminada en macOS/Linux:

```bash
chmod +x scripts/uninstall.sh
scripts/uninstall.sh
```

Si instalaste sin `sudo` en `~/.local`, indica el mismo prefijo:

```bash
scripts/uninstall.sh --prefix "$HOME/.local"
```

En Windows:

```powershell
.\scripts\uninstall.ps1
```

Si usaste un destino Windows diferente:

```powershell
.\scripts\uninstall.ps1 -Prefix "C:\ruta\usada"
```

Los desinstaladores eliminan únicamente `imgrestore` y su entrada de `PATH`
cuando corresponde. No eliminan OpenCV, Meson, Ninja, vcpkg, compiladores,
imágenes ni el código fuente.

## Modelo numérico

Con `g` fijo y `f^0 = g`, cada actualización usa:

```text
f^(k+1)(x) =
    (g(x) + lambda * suma de vecinos válidos)
    / (1 + lambda * número de vecinos válidos)
```

La vecindad es 4-conexa: arriba, abajo, izquierda y derecha. Las esquinas
tienen dos vecinos, los bordes tres y el interior cuatro. Las imágenes BGR se
procesan por canal.

Gauss-Seidel recorre filas de arriba hacia abajo y columnas de izquierda a
derecha. Red-Black actualiza primero `(x+y)%2 == 0` y después `(x+y)%2 == 1`,
con sincronización entre ambas fases.

## Licencia

MIT. Consulta `LICENSE`.
