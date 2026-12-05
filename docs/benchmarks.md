# Benchmarks DeSiGNAR (S4.4)

Medidas de **insert + search** (RbTree, HashMap) e **insert + top/pop** (DynHeap).
Build: **Release -O2** (`cmake -DCMAKE_BUILD_TYPE=Release`), una sola hebra.
Repeticiones: **11**; se reporta la **mediana** en microsegundos (µs).
Semilla fija: `42`. Máquina: Linux x86_64 / GCC 15.2.0.

## RbTree (Designar::RbTree<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| RbTree         |    100 |         7.50 |         1.30 |
| RbTree         |   1000 |       132.60 |        50.30 |
| RbTree         |  10000 |      1982.90 |      1060.20 |

## HashMap (Designar::OpenAddressingHashTable<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| OpenAddrHash   |    100 |         3.00 |         1.00 |
| OpenAddrHash   |   1000 |        31.10 |        12.40 |
| OpenAddrHash   |  10000 |       318.10 |       142.80 |

## DynHeap (Designar::DynHeap<int>) — insert + top/pop

| Estructura | n | insert (µs) | extract (µs) |
|------------|---|-------------|----------------|
| DynHeap        |    100 |         0.60 |         1.40 |
| DynHeap        |   1000 |        10.60 |        52.50 |
| DynHeap        |  10000 |       155.50 |       801.00 |

## Metodología

1. **Datos:** enteros `0..n-1` barajados (Fisher-Yates) para insert; consultas aleatorias uniformes en el mismo rango para search.
2. **Repeticiones:** 11 corridas independientes por tamaño; cada corrida construye la estructura desde cero.
3. **Mediana:** reduce el efecto de outliers del planificador y del SO; no se usa media.
4. **Compilación:** build Release; el target añade `-O2 -march=native` en GCC/Clang.
   `cmake --build build-rel --parallel`.
5. **Entorno:** una sola hebra, sin sanitizers; no se fija el governor de CPU ni se aísla el núcleo.
6. **Qué no se mide:** `search` en Heap (no existe), `remove` en Tree/HashMap, iteración, memoria.

## Resumen comparativo (insert + search/extract combinado)

| n | RbTree insert+search | OpenAddrHash insert+search | DynHeap insert+extract |
|---|---------------------|----------------------------|------------------------|
| 100 | 8.80 | 4.00 | 2.00 |
| 1000 | 182.90 | 43.50 | 63.10 |
| 10000 | 3043.10 | 460.90 | 956.50 |

---
*Generado automáticamente por `benchmarks/benchmarks.cpp` (S4.4).*
