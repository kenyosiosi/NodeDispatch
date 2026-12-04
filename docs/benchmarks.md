# Benchmarks DeSiGNAR (S4.4)

Medidas de **insert + search** (RbTree, HashMap) e **insert + top/pop** (DynHeap).
Build: **Release -O2** (`cmake -DCMAKE_BUILD_TYPE=Release`), una sola hebra.
Repeticiones: **11**; se reporta la **mediana** en microsegundos (µs).
Semilla fija: `42`. Máquina: Linux x86_64 / GCC 15.2.0.

## RbTree (Designar::RbTree<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| RbTree         |    100 |         7.30 |         1.50 |
| RbTree         |   1000 |       124.20 |        47.10 |
| RbTree         |  10000 |      1978.10 |      1054.20 |

## HashMap (Designar::OpenAddressingHashTable<int>) — insert + search

| Estructura | n | insert (µs) | search (µs) |
|------------|---|-------------|-------------|
| OpenAddrHash   |    100 |         2.70 |         1.00 |
| OpenAddrHash   |   1000 |        29.60 |        12.00 |
| OpenAddrHash   |  10000 |       354.60 |       152.90 |

## DynHeap (Designar::DynHeap<int>) — insert + top/pop

| Estructura | n | insert (µs) | extract (µs) |
|------------|---|-------------|----------------|
| DynHeap        |    100 |         0.70 |         1.40 |
| DynHeap        |   1000 |        10.50 |        51.90 |
| DynHeap        |  10000 |       153.00 |       790.50 |

## Metodología

1. **Datos:** enteros `0..n-1` barajados (Fisher-Yates) para insert; consultas aleatorias uniformes en el mismo rango para search.
2. **Repeticiones:** 11 corridas independientes por tamaño; cada corrida construye la estructura desde cero.
3. **Mediana:** elimina outliers de GC/jitter del SO; no se usa media.
4. **Compilación:** `cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-O2 -march=native"`;
   `cmake --build build-rel --parallel`.
5. **Entorno:** una sola hebra, sin sanitizers, CPU en *performance* governor si está disponible.
6. **Qué no se mide:** `search` en Heap (no existe), `remove` en Tree/HashMap, iteración, memoria.

## Resumen comparativo (insert + search/extract combinado)

| n | RbTree insert+search | OpenAddrHash insert+search | DynHeap insert+extract |
|---|---------------------|----------------------------|------------------------|
| 100 | 8.80 | 3.70 | 2.10 |
| 1000 | 171.30 | 41.60 | 62.40 |
| 10000 | 3032.30 | 507.50 | 943.50 |

---
*Generado automáticamente por `benchmarks/benchmarks.cpp` (S4.4).*
