# Instrucciones de compilación y ejecución

NodeDispatch es un motor de logística en memoria escrito en C++17. El entregable
es la **interfaz gráfica** (`nodedispatch_gui`), hecha con SFML 2.6.1. Esta guía
cubre Linux, Windows y macOS.

La primera configuración descarga dependencias por red con `FetchContent`
(DeSiGNAR v4.0.1, doctest v2.5.3 y SFML 2.6.1). Necesitas Git y conexión a
internet; después del primer build ya no hace falta red.

> **Alcance de esta guía:** los comandos de Linux/WSL están probados en el
> entorno del autor. Las secciones de Windows y macOS están escritas a partir de
> la documentación oficial y del código, pero **no se han podido ejecutar** en
> esas máquinas todavía. Si algo falla, la sección de problemas frecuentes
> cubre los casos conocidos.

---

## 1. Requisitos por sistema

| Sistema | Compilador | CMake | Otras dependencias |
| :--- | :--- | :--- | :--- |
| Linux (Ubuntu/Debian) | `g++` (C++17) | ≥ 3.20 | X11, OpenGL, FreeType, udev |
| Linux (Fedora) | `gcc-c++` | ≥ 3.20 | equivalentes con `dnf` |
| Windows (MSYS2 UCRT64) | `g++` 13+ (MinGW-w64) | ≥ 3.20 | Ninja; **SFML no se instala a mano** |
| Windows (MSVC) | Visual Studio 2022 | ≥ 3.20 | workload "Desktop development with C++" |
| macOS (Intel y Apple Silicon) | AppleClang | ≥ 3.20 | Xcode Command Line Tools; **no hace falta brew** |

SFML 2.6.1 se compila desde el código fuente que descarga CMake y trae sus
propias dependencias: en Windows incluye FreeType precompilado para MSVC y
MinGW; en macOS incluye `freetype.framework` universal (x86_64 + arm64).

---

## 2. Linux (Ubuntu/Debian)

Instala el compilador, CMake y las librerías que necesita SFML:

```bash
sudo apt update
sudo apt install -y build-essential cmake git \
  libx11-dev libxrandr-dev libxcursor-dev libxi-dev \
  libgl1-mesa-dev libfreetype6-dev libudev-dev
```

Compila y ejecuta:

```bash
git clone https://github.com/kenyosiosi/NodeDispatch.git
cd NodeDispatch

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SFML=ON
cmake --build build --parallel
./build/nodedispatch_gui
```

### Fedora

```bash
sudo dnf install -y gcc-c++ cmake git \
  libX11-devel libXrandr-devel libXcursor-devel libXi-devel \
  mesa-libGL-devel freetype-devel systemd-devel
```

Los comandos de compilación son los mismos.

---

## 3. Windows con MSYS2 (UCRT64) — camino principal

Este es el camino recomendado en Windows: usa GCC 13+ de MSYS2 y el generador
Ninja (el entorno confirmado del autor: g++ 16.2.0, CMake 4.4.4, Ninja 1.13.2).

1. Instala MSYS2 desde <https://www.msys2.org/> si no lo tienes.
2. Abre la terminal **"MSYS2 UCRT64"** (importante: no "MSYS2 MSYS" ni
   "MINGW64").
3. Actualiza el sistema y reinicia la terminal si te lo pide:

   ```bash
   pacman -Syu
   ```

4. Instala compilador, CMake, Ninja y Git:

   ```bash
   pacman -S --needed \
     mingw-w64-ucrt-x86_64-gcc \
     mingw-w64-ucrt-x86_64-cmake \
     mingw-w64-ucrt-x86_64-ninja \
     git
   ```

5. Si `cmake` o `g++` no aparecen, añade `C:\msys64\ucrt64\bin` al `PATH` de
   Windows (Variables de entorno → `Path` → Nuevo), cierra y reabre la
   terminal.

6. Clona y compila (las rutas en MSYS2 se escriben con `/c/...`):

   ```bash
   cd /c/Users/<tu-usuario>/NodeDispatch

   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SFML=ON
   cmake --build build --parallel
   ./build/nodedispatch_gui.exe
   ```

El ejecutable queda en `build/nodedispatch_gui.exe` y la fuente en
`build/assets/DejaVuSans.ttf` (CMake la copia automáticamente al terminar la
compilación). No instales SFML con `pacman`: el proyecto fija la versión 2.6.1 y
la descarga él mismo.

> Si prefieres la terminal **"MSYS2 MINGW64"**, cambia el prefijo de los
> paquetes a `mingw-w64-x86_64-*` y usa esa terminal para compilar.

---

## 4. Windows con MSVC / Visual Studio 2022 (alternativa)

Requiere Visual Studio 2022 con el workload **"Desktop development with C++"**
(incluye CMake y Ninja). Clona el repositorio en el disco de Windows, no en una
ruta UNC de WSL.

```powershell
cd C:\Users\<tu-usuario>\NodeDispatch

cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_CXX_FLAGS="/utf-8" -DBUILD_SFML=ON
cmake --build build --config Release --parallel
.\build\Release\nodedispatch_gui.exe
```

`/utf-8` evita el warning C4819 con los comentarios en español.

**Ojo con la ruta del ejecutable:** Visual Studio es un generador multi-config,
así que el binario y los assets quedan en `build\Release\`, no en `build\`.
Ejecuta exactamente `.\build\Release\nodedispatch_gui.exe`.

---

## 5. macOS (Intel y Apple Silicon)

Solo necesitas las herramientas de línea de comandos de Xcode y CMake. **No
hace falta instalar FreeType ni SFML con Homebrew**: SFML 2.6.1 trae un
`freetype.framework` universal que funciona en Intel y en Apple Silicon.

```bash
xcode-select --install        # si no lo has hecho nunca
brew install cmake            # o descarga el instalador de cmake.org

git clone https://github.com/kenyosiosi/NodeDispatch.git
cd NodeDispatch

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SFML=ON
cmake --build build --parallel
./build/nodedispatch_gui
```

Si `brew` no está instalado, puedes usar el instalador oficial de CMake; la guía
no depende de Homebrew para nada más. La primera compilación tarda varios
minutos porque descarga y compila SFML.

> La app no está firmada ni notarizada: al ejecutarla desde la terminal no hay
> problema. Si macOS la bloquea al abrirla desde Finder, usa clic derecho →
> Abrir.

---

## 6. Verificación rápida (humo)

Al arrancar, la ventana debe mostrar **texto legible** (no cuadros vacíos) y
estas pestañas: Registrar (F1), Clientes (F2), Agencias (F3), Operar (F4),
Rastrear (F5), Reportes (F6) y Ayuda (F7).

Datos de ejemplo que trae la aplicación:

- **5 agencias**: `AG-CCS`, `AG-CCS-CH`, `AG-CCS-BA`, `AG-CCS-BA-CF`, `AG-VAL`.
- **3 clientes**: `V-1`, `V-2`, `V-3`.
- **2 paquetes**: `ND-20260101-000001` y `ND-20260101-000002`, ambos "En
  agencia" en `AG-CCS-CH`.
- En **Reportes (F6)** la recaudación debe ser `15,00`.

Para comprobar que la interfaz responde:

1. Pulsa **F7** (Ayuda) y usa el botón **"Restablecer datos de ejemplo"**. La
   aplicación vuelve al estado de arriba sin reiniciar.
2. Pulsa **F1** (Registrar), escribe un código y usa "Registrar paquete"; el
   paquete aparece en **F6** y se puede rastrear en **F5**.

**Persistencia:** la aplicación guarda `nodedispatch.dat` en el directorio desde
el que la ejecutas al cerrarse, y lo recarga al arrancar. Si quieres ver la
semilla otra vez, borra ese archivo o usa el botón de restablecer.

---

## 7. Problemas frecuentes

- **"SFML no descarga" / falla la primera configuración.** Es red o Git:
  comprueba proxy/firewall, reintenta y asegúrate de tener conexión. El
  resultado se cachea en `build/_deps`; no borres `build/` si no hace falta.
- **Linux sin entorno gráfico (servidor/SSH).** La GUI necesita un display. Si
  no lo hay, el programa no abre ventana: usa una máquina con escritorio, X11
  forwarding (`ssh -X`) o una VM. No es un fallo de compilación.
- **Título "NodeDispatch - Sin fuente (texto deshabilitado)" o ventana sin
  texto.** No se encontró `assets/DejaVuSans.ttf` junto al ejecutable. Comprueba
  que existe `<carpeta del ejecutable>/assets/DejaVuSans.ttf`; si falta, vuelve
  a compilar (CMake copia `assets/` al terminar).
- **Windows: el texto no se dibuja con el usuario `C:\Users\José...`.** SFML 2.6
  abre la fuente con ruta estrecha (no Unicode). Si te pasa, mueve el proyecto a
  una ruta ASCII, por ejemplo `C:\dev\NodeDispatch`.
- **Windows: rutas muy largas (más de 259 caracteres).** Windows trunca la ruta
  del ejecutable; la GUI abre sin texto y avisa por consola, pero no se cae.
  Clona en una ruta corta.
- **Windows MSYS2: `cmake` no encuentra `g++`.** El `PATH` no incluye
  `C:\msys64\ucrt64\bin`, o estás en la terminal equivocada (debe ser "MSYS2
  UCRT64").
- **Windows MSYS2: falta `ninja`.** Instálalo con
  `pacman -S mingw-w64-ucrt-x86_64-ninja`.
- **Windows MSVC: error C4819 por caracteres no ASCII.** Añade
  `-DCMAKE_CXX_FLAGS="/utf-8"` al configurar.
- **macOS: la ventana abre sin texto.** Es el mismo caso de fuente no
  encontrada; no hay crash. Verifica `build/assets/DejaVuSans.ttf`.

---

## 8. Nota sobre la CLI

El repositorio incluye una CLI (`nodedispatch_cli`) que se usa como arnés
interno de pruebas y en el CI (guiones `scripts/cli_demo.txt` y
`scripts/cli_edge_cases.txt`). **No forma parte del entregable ni de la
presentación**: el producto es la interfaz gráfica. Solo se menciona por si el
profesor pregunta cómo se ejecutan las pruebas.

```bash
./build/nodedispatch_cli --script scripts/cli_demo.txt
```

---

## 9. Sobre `BUILD_SFML`

Hoy la opción `BUILD_SFML` está **desactivada por defecto** en `CMakeLists.txt`
para no exigir SFML en cualquier build. Por eso todos los comandos de esta guía
pasan `-DBUILD_SFML=ON` de forma explícita. Si en el futuro el valor por
defecto cambia a `ON`, el flag se puede omitir; con `OFF` solo se compilan el
núcleo y la CLI, no la GUI.
