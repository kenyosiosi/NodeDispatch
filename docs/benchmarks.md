# Benchmarks DeSiGNAR (S4.4)

Medidas de **insert + search** (RbTree, HashMap), **insert + top/pop** (DynHeap) y **append + history** del dominio (AuditLog).
Build: **Release -O2** (`cmake -DCMAKE_BUILD_TYPE=Release`), una sola hebra.
Repeticiones: **11**; se reporta la **mediana** en microsegundos (µs).
Semilla fija: `42`. Máquina: Linux x86_64 / GCC 15.2.0.

## RbTree (Designar::RbTree<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| RbTree         |    100 |         7.00 |         1.40 |
| RbTree         |   1000 |       133.70 |        49.20 |
| RbTree         |  10000 |      2158.10 |      1119.30 |

## HashMap (Designar::OpenAddressingHashTable<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| OpenAddrHash   |    100 |         2.80 |         0.90 |
| OpenAddrHash   |   1000 |        30.00 |        11.80 |
| OpenAddrHash   |  10000 |       377.40 |       151.40 |

## DynHeap (Designar::DynHeap<int>) — insert + top/pop

| Estructura | n | insert (µs) | extract (µs) |
|------------|---|-------------|----------------|
| DynHeap        |    100 |         0.60 |         1.40 |
| DynHeap        |   1000 |        10.60 |        55.40 |
| DynHeap        |  10000 |       154.50 |       839.20 |

## AuditLog (dominio) — append + history por paquete

| Eventos | append (µs) | history de un paquete (µs) |
|---------|-------------|----------------------------|
| 100000 | 38152.00 | 10522.61 |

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
| 100 | 8.40 | 3.70 | 2.00 |
| 1000 | 182.90 | 41.80 | 66.00 |
| 10000 | 3277.40 | 528.80 | 993.70 |

---
*Generado automáticamente por `benchmarks/benchmarks.cpp` (S4.4).*
