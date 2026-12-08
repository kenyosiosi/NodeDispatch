# NodeDispatch 📦🚛

[![CI](https://github.com/kenyosiosi/NodeDispatch/actions/workflows/ci.yml/badge.svg?branch=development)](https://github.com/kenyosiosi/NodeDispatch/actions/workflows/ci.yml)

> **Core Engine de Logística y Distribución de Paquetes**
>
> *Proyecto para la asignatura Programación 3 — Universidad de Los Andes.*

## 📌 Estado del Proyecto

**Versión:** `0.1.0` — Semana 1 en progreso (build + tipos base + smoke test).

El repositorio ya cuenta con la especificación técnica corregida en
[`docs/SDD.md`](docs/SDD.md), el esqueleto de carpetas, el `.gitignore`, el
`CMakeLists.txt` con DeSiGNAR v4.0.1 vía `FetchContent`, el smoke test S1.0 que
valida las cinco estructuras (`MTreeNode`, `TreeMap`/`RbTree`, `HashMap`,
`DynHeap` y `DynArray`) y el módulo **GeographicHierarchy (S2.1)** con su suite
de pruebas.

## 👥 Autores

* **Keny Rondón** — *Desarrollador / Coautor*
* **Rafael Castillo** — *Desarrollador / Coautor*

## 🎯 Visión General

**NodeDispatch** es un motor logístico en memoria escrito en **C++17** y construido
obligatoriamente sobre la biblioteca de estructuras de datos **DeSiGNAR v4.0.1**.
Gestiona la jerarquía geográfica de agencias, el inventario de encomiendas, el
rastreo global y la priorización de cargas para la flota de reparto.

Incluye un modelo financiero (Prepago vs Cobro Destino) y de entrega (Retiro en
Agencia vs Última Milla). El núcleo es independiente de la presentación: el
producto que se entrega al cliente es la **interfaz gráfica SFML**; la CLI se
mantiene como herramienta interna de pruebas.

## 🛠️ Mapeo con DeSiGNAR

| Módulo | Responsabilidad | Estructura DeSiGNAR |
| :--- | :--- | :--- |
| **Geographic Hierarchy** | Jerarquía N-aria de agencias | `MTreeNode<Agency>` + índice `HashMap` |
| **Inventory Index** | Stock ordenado por agencia | `TreeMap` con backend `RbTree` |
| **Tracking Engine** | Rastreo global de paquetes | `HashMap<std::string, Package>` |
| **Priority Dispatch Queue** | Cola de despacho por prioridad | `DynHeap` |
| **Client Index** | Clientes normalizados | `HashMap<std::string, Client>` |
| **Audit Log** | Historial de eventos | `DLList<PackageEvent>` |
| **Reports** | Resultados de consultas | `DynArray<T>` |

> Nota: en DeSiGNAR v4.0.1, `Designar::Tree` es un **árbol binario de búsqueda no
> balanceado**, no un árbol N-ario. La jerarquía se modela con
> `Designar::MTreeNode`. Los detalles están en el [SDD](docs/SDD.md).

## 📂 Estructura del Repositorio

```
NodeDispatch/
├── assets/                 # Recursos para la capa SFML (fuentes, iconos)
├── docs/
│   └── SDD.md              # Software Design Document (Especificación v1.1)
├── include/
│   └── nodedispatch/       # Cabeceras del núcleo
│       ├── types.hpp       # Enums, OperationResult y tipos de valor
│       ├── agency.hpp      # Agency
│       ├── client.hpp      # Client
│       ├── package.hpp     # Package, DispatchEntry, PackageEvent
│       └── geographic_hierarchy.hpp  # Jerarquía de agencias (MTreeNode + HashMap)
├── src/
│   └── geographic_hierarchy.cpp      # S2.1: árbol N-ario e índice O(1)
├── tests/
│   ├── smoke_test.cpp      # S1.0: validación de las 5 estructuras DeSiGNAR
│   └── hierarchy_test.cpp  # S2.1: casos de la jerarquía geográfica
├── third_party/            # Dependencias adicionales (DeSiGNAR vía FetchContent)
├── .gitignore
├── CMakeLists.txt          # DeSiGNAR v4.0.1 + targets del núcleo
└── README.md
```

## 🧰 Requisitos

* Compilador con soporte **C++17** (GCC 9+, Clang 10+ o MSVC 2019+).
* **CMake 3.20** o superior.
* **DeSiGNAR v4.0.1** (<https://github.com/R3mmurd/DeSiGNAR>), integrado como
  submódulo o mediante `FetchContent`.

## 🔨 Build

Requisitos: **CMake 3.20+** y un compilador **C++17**. `FetchContent` descarga y
compila DeSiGNAR v4.0.1 automáticamente en `build/_deps/`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
# o directamente:
./build/smoke_test
./build/hierarchy_test
```

El **smoke test S1.0** (`tests/smoke_test.cpp`) valida las cinco estructuras del
núcleo con la API real de DeSiGNAR. La integración fija el tag `v4.0.1` y
desactiva los ejemplos y pruebas de la biblioteca:

```cmake
set(DESIGNAR_BUILD_TESTS   OFF CACHE BOOL "" FORCE)
set(DESIGNAR_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
```

### 🧪 Pruebas

La suite usa **doctest** (framework de cabecera única, fijado por `FetchContent`
en `v2.5.3`, igual que DeSiGNAR). El ejecutable `nodedispatch_tests` agrupa los
archivos listados en el target `nodedispatch_tests` y `ctest` registra un caso
por cada `TEST_CASE` mediante `doctest_discover_tests`, con el prefijo `unit.`:

```bash
ctest --test-dir build --output-on-failure                 # suite completa
ctest --test-dir build -R "^unit\." --output-on-failure    # solo doctest
```

El smoke test S1.0 (`smoke_test`) se mantiene como caso independiente de CTest.

### 🎮 Interfaz gráfica (producto principal)

La GUI requiere SFML 2.6.x. Con `BUILD_SFML=ON` se compila el target
`nodedispatch_gui`:

| Tecla | Pantalla | Para qué |
| :--- | :--- | :--- |
| `F1` | Registrar | Cliente existente + agencia + peso + importe + pago + entrega + nivel |
| `F2` | Clientes | Crear, listar y corregir datos (la cédula es la clave y no cambia) |
| `F3` | Agencias | Crear con padre, ver el árbol y renombrar |
| `F4` | Operar | Escanear, despachar, a reparto, entregar, devolver, cancelar, marcar pagado |
| `F5` | Rastrear | Estado actual y línea de tiempo con la sede de cada evento |
| `F6` | Reportes | Ingresos, paquetes por estado y totales por agencia |
| `F7` | Ayuda | Guion de la demo, controles y reinicio |

`Tab` cambia de campo, `Enter` ejecuta la acción principal, `Esc` sale guardando.
El ratón funciona en campos, botones y filas. El estado se guarda solo en
`nodedispatch.dat`.

**Dependencias del sistema (Ubuntu/Debian):**

```bash
sudo apt-get install -y \
  libx11-dev libxrandr-dev libxcursor-dev libxi-dev \
  libgl1-mesa-dev libfreetype6-dev libudev-dev
```

**Build local:**

```bash
cmake -S . -B build-gui -DCMAKE_BUILD_TYPE=Debug -DBUILD_SFML=ON
cmake --build build-gui --target nodedispatch_gui --parallel 4
./build-gui/nodedispatch_gui
```

El CI ejecuta este build en el job `build-gui` para detectar roturas.

La CLI (`build/nodedispatch_cli`) sigue disponible para pruebas de dominio:

```bash
./build/nodedispatch_cli --script scripts/cli_demo.txt
```

## 🔄 Flujo de Trabajo Git (GitFlow)

* **`main`**: rama estable de producción / entregas oficiales.
* **`development`**: rama principal de integración continua.
* **`feature/*`**: ramas de desarrollo modular (`feature/hierarchy`,
  `feature/inventory`, `feature/tracking`, `feature/dispatch`, etc.).

Las características se integran a `development` mediante *pull requests* y, una vez
estables, `development` se fusiona en `main`.

## 📄 Documentación Completa

La arquitectura técnica detallada, el modelo de datos en C++, la máquina de estados,
la API de la fachada, el plan de pruebas, la trazabilidad con la materia y el plan
de 4 semanas están en el
[SDD v1.1 en `docs/SDD.md`](docs/SDD.md).

## 📦 Entrega portable (Linux)

```bash
bash scripts/package-linux.sh
```

Deja `dist/NodeDispatch-1.0.0-linux-x86_64.zip` con el binario, la fuente en
`assets/` y un `LEEME.txt`. No hace falta compilar nada en la máquina del
cliente: se descomprime y se ejecuta `run.sh`.

SFML y la libstdc++ se enlazan estáticamente, así que el ZIP no depende de la
libstdc++ donde se compiló. Queda glibc: el binario pide **2.38** (Ubuntu 24.04+,
Debian 13+, Fedora 39+), que es lo que arrastra la libstdc++ estática. Para bajar
ese mínimo habría que compilar el paquete en una distro más vieja.

`scripts/package-linux.sh` saca la versión del `project(... VERSION ...)` de
`CMakeLists.txt` y compila con 4 hilos (`JOBS`) porque SFML entero agota la
memoria de WSL si se lanzan todos los núcleos.

El mismo script deja además `dist/NodeDispatch-1.0.0-x86_64.AppImage`. Se abre
con doble clic o con `./NodeDispatch-1.0.0-x86_64.AppImage`; el ZIP sigue
disponible como respaldo. Requisitos y límites:

- El AppImage se construye en Ubuntu 24.04 y pide **glibc 2.38** (Igual que el
  ZIP). No incluye X11, Xrandr, Xcursor, udev, freetype, zlib ni bz2: los toma
  del escritorio, que ya los tiene.
- En Ubuntu 22.04+ el runtime necesita **FUSE2** (`libfuse2`). Si no está, se
  puede abrir con `--appimage-extract-and-run` (o exportando
  `APPIMAGE_EXTRACT_AND_RUN=1`). En contenedores y CI se usa esa misma opción.
- Los datos se guardan en `$XDG_DATA_HOME/nodedispatch`, o en
  `~/.local/share/nodedispatch` si `XDG_DATA_HOME` no está definida. Si `HOME`
  es de solo lectura, la app arranca en modo demo con un directorio temporal.
- Para reconstruir el AppImage hace falta `curl`: el script descarga
  `appimagetool` (commit `5735cc5`) a un directorio temporal, verifica su
  SHA-256 y lo borra al terminar. Si aguas arriba cambia el binario, la
  comprobación falla en vez de ejecutar una versión desconocida.
