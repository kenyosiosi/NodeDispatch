# Cobertura de pruebas (S4.6)

> Snapshot de S4.6: el recuento es 117/117 y las cifras son anteriores a la
> auditoría de S3.1/S4.2 y al empaquetado de S4.13. El total actual de `ctest`
> sobre `development` es 136/136; este documento no se ha vuelto a medir.

Reporte generado con **gcovr** sobre la build instrumentada de la suite de
doctest/CTest. Mide cobertura de **líneas** del código propio (`src/`,
`include/` y el modelo de la GUI); no incluye `tests/` ni `_deps/`.

## Metodología

```bash
cmake -S . -B build-coverage -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fprofile-arcs -ftest-coverage -fno-omit-frame-pointer" \
  -DBUILD_SFML=OFF
cmake --build build-coverage --parallel 2
ctest --test-dir build-coverage --output-on-failure
gcovr -r . --filter 'src/' --filter 'include/' --filter 'demo/gui_model.cpp' \
  --txt --txt-metric line
```

- Herramientas: GCC 15.2.0, gcovr 8.9.
- Resultado de la corrida: **117/117 tests verdes**.
- No hay gate de cobertura en CI: el número es informativo (DoD de S4.6).

## Resumen

| Ámbito | Líneas | Ejecutadas | Cobertura |
| :--- | ---: | ---: | ---: |
| Núcleo (`src/` sin CLI) | 869 | 803 | **92%** |
| CLI (`src/cli_main.cpp`) | 320 | 283 | **88%** |
| Modelo GUI (`demo/gui_model.cpp`) | 167 | 163 | **97%** |
| Cabeceras (`include/`) | 43 | 41 | **95%** |
| **Total** | **1398** | **1289** | **92%** |

## Detalle por archivo

| Archivo | Líneas | Ejecutadas | Cobertura |
| :--- | ---: | ---: | ---: |
| `src/node_dispatch.cpp` | 460 | 415 | 90% |
| `src/geographic_hierarchy.cpp` | 89 | 83 | 93% |
| `src/tracking_engine.cpp` | 75 | 71 | 94% |
| `src/inventory_index.cpp` | 51 | 49 | 96% |
| `src/tracking_code.cpp` | 45 | 45 | 100% |
| `src/dispatch_queue.cpp` | 43 | 40 | 93% |
| `src/reports.cpp` | 41 | 38 | 92% |
| `src/audit_log.cpp` | 31 | 29 | 93% |
| `src/client_index.cpp` | 28 | 27 | 96% |
| `src/dispatch_cmp.cpp` | 6 | 6 | 100% |
| `src/cli_main.cpp` | 320 | 283 | 88% |
| `demo/gui_model.cpp` | 167 | 163 | 97% |
| `include/nodedispatch/types.hpp` | 13 | 12 | 92% |
| `include/nodedispatch/package.hpp` | 5 | 5 | 100% |
| `include/nodedispatch/tracking_code.hpp` | 3 | 3 | 100% |
| Resto de cabeceras | 7 | 7 | 100% |

## Notas

- Las líneas sin cubrir del núcleo están concentradas en ramas defensivas de
  `node_dispatch.cpp` (validaciones de entradas imposibles de construir desde la
  fachada) y en rutas de error de la CLI.
- El modelo de la GUI se prueba sin SFML, por eso su cobertura entra en el
  reporte aunque la ventana no se abra en CI.
- Este documento no sustituye a los tests: solo evidencia qué rutas ejercita la
  suite actual.
