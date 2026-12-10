// -----------------------------------------------------------------------------
// NodeDispatch - Benchmarks de estructuras DeSiGNAR (S4.4)
// -----------------------------------------------------------------------------
// Mide insert + search en RbTree, HashMap y insert + top/pop en DynHeap.
// n = 100, 1000, 10000. Varias repeticiones, mediana. Build Release -O2.
// -----------------------------------------------------------------------------

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include <rbtree.hpp>
#include <openhash.hpp>
#include <heap.hpp>

#include "nodedispatch/audit_log.hpp"

using namespace std::chrono;
using Clock = high_resolution_clock;

namespace Designar {

// ============================================================================
// RbTree<int> - insert + search (red-black tree)
// ============================================================================
struct RbTreeBench {
    using Tree = Designar::RbTree<int>;

    static void bench_insert_search(std::vector<int>& data, std::vector<int>& queries, int reps, double& median_insert, double& median_search) {
        std::vector<double> insert_times, search_times;
        for (int r = 0; r < reps; ++r) {
            Tree tree;
            auto t0 = Clock::now();
            for (int v : data) {
                tree.insert(v);
            }
            auto t1 = Clock::now();
            for (int q : queries) {
                tree.search(q);
            }
            auto t2 = Clock::now();
            insert_times.push_back(duration<double, std::micro>(t1 - t0).count());
            search_times.push_back(duration<double, std::micro>(t2 - t1).count());
        }
        std::sort(insert_times.begin(), insert_times.end());
        std::sort(search_times.begin(), search_times.end());
        median_insert = insert_times[reps / 2];
        median_search = search_times[reps / 2];
    }
};

// ============================================================================
// HashMap (OpenAddressingHashTable) - insert + search
// ============================================================================
struct HashMapBench {
    using Map = Designar::OpenAddressingHashTable<int>;

    static void bench_insert_search(std::vector<int>& data, std::vector<int>& queries, int reps, double& median_insert, double& median_search) {
        std::vector<double> insert_times, search_times;
        for (int r = 0; r < reps; ++r) {
            // Constructor con tamaño inicial para evitar rehashes
            Map map(static_cast<typename Map::SizeType>(data.size() * 2));
            auto t0 = Clock::now();
            for (int v : data) {
                map.insert(v);
            }
            auto t1 = Clock::now();
            for (int q : queries) {
                map.search(q);
            }
            auto t2 = Clock::now();
            insert_times.push_back(duration<double, std::micro>(t1 - t0).count());
            search_times.push_back(duration<double, std::micro>(t2 - t1).count());
        }
        std::sort(insert_times.begin(), insert_times.end());
        std::sort(search_times.begin(), search_times.end());
        median_insert = insert_times[reps / 2];
        median_search = search_times[reps / 2];
    }
};

// ============================================================================
// DynHeap - insert + top/pop
// No tiene search, así que medimos insert + extract min (get())
// ============================================================================
struct HeapBench {
    using Heap = Designar::DynHeap<int>;

    static void bench_insert_extract(std::vector<int>& data, int reps, double& median_insert, double& median_extract) {
        std::vector<double> insert_times, extract_times;
        for (int r = 0; r < reps; ++r) {
            Heap heap;
            auto t0 = Clock::now();
            for (int v : data) {
                heap.insert(v);
            }
            auto t1 = Clock::now();
            while (!heap.is_empty()) {
                heap.get(); // extrae y elimina el mínimo
            }
            auto t2 = Clock::now();
            insert_times.push_back(duration<double, std::micro>(t1 - t0).count());
            extract_times.push_back(duration<double, std::micro>(t2 - t1).count());
        }
        std::sort(insert_times.begin(), insert_times.end());
        std::sort(extract_times.begin(), extract_times.end());
        median_insert = insert_times[reps / 2];
        median_extract = extract_times[reps / 2];
    }
};

} // namespace Designar

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static std::vector<int> generate_data(size_t n, std::mt19937& rng) {
    std::vector<int> data(n);
    for (size_t i = 0; i < n; ++i) data[i] = static_cast<int>(i);
    std::shuffle(data.begin(), data.end(), rng);
    return data;
}

static std::vector<int> generate_queries(size_t n, size_t data_size, std::mt19937& rng) {
    std::vector<int> queries(n);
    std::uniform_int_distribution<int> dist(0, static_cast<int>(data_size) - 1);
    for (size_t i = 0; i < n; ++i) queries[i] = dist(rng);
    return queries;
}

static void print_row(const char* struct_name, size_t n, double insert_us, double search_us, std::ostream& out) {
    out << "| " << std::left << std::setw(14) << struct_name
        << " | " << std::right << std::setw(6) << n
        << " | " << std::setw(12) << std::fixed << std::setprecision(2) << insert_us
        << " | " << std::setw(12) << search_us << " |\n";
}

static void print_heap_row(const char* struct_name, size_t n, double insert_us, double extract_us, std::ostream& out) {
    out << "| " << std::left << std::setw(14) << struct_name
        << " | " << std::right << std::setw(6) << n
        << " | " << std::setw(12) << std::fixed << std::setprecision(2) << insert_us
        << " | " << std::setw(12) << extract_us << " |\n";
}

// Versión del compilador y arquitectura reales, para no afirmar datos de otra
// máquina en el documento generado.
static const char* compiler_version() {
#if defined(__VERSION__)
    return __VERSION__;
#else
    return "compilador desconocido";
#endif
}

static const char* arch_name() {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86";
#else
    return "arquitectura desconocida";
#endif
}

int main() {
    enum { kSizes = 3 };
    const size_t sizes[kSizes] = {100, 1000, 10000};
    const int reps = 11; // impar para mediana
    std::mt19937 rng(42); // semilla fija

    // Resultados por n, para que el resumen reuse las mismas medidas en lugar
    // de volver a correr los benchmarks (que daría cifras distintas).
    double rb_ins[kSizes] = {0}, rb_srch[kSizes] = {0};
    double hm_ins[kSizes] = {0}, hm_srch[kSizes] = {0};
    double hp_ins[kSizes] = {0}, hp_ext[kSizes] = {0};

    std::ofstream md("docs/benchmarks.md");
    if (!md) {
        std::cerr << "No se pudo crear docs/benchmarks.md\n";
        return 1;
    }

    md << "# Benchmarks DeSiGNAR (S4.4)\n\n";
    md << "Medidas de **insert + search** (RbTree, HashMap), **insert + top/pop** (DynHeap) y **append + history** del dominio (AuditLog).\n";
    md << "Build: **Release -O2** (`cmake -DCMAKE_BUILD_TYPE=Release`), una sola hebra.\n";
    md << "Repeticiones: **" << reps << "**; se reporta la **mediana** en microsegundos (µs).\n";
    md << "Semilla fija: `42`. Máquina: Linux " << arch_name()
       << " / GCC " << compiler_version() << ".\n\n";

    // --- RbTree ---
    md << "## RbTree (Designar::RbTree<int>) — insert + search\n\n";
    md << "| Estructura | n | insert (µs) | search (µs) |\n";
    md << "|------------|---|-------------|-------------|\n";
    for (size_t i = 0; i < kSizes; ++i) {
        const size_t n = sizes[i];
        auto data = generate_data(n, rng);
        auto queries = generate_queries(n, n, rng);
        Designar::RbTreeBench::bench_insert_search(data, queries, reps, rb_ins[i], rb_srch[i]);
        print_row("RbTree", n, rb_ins[i], rb_srch[i], md);
        std::cout << "RbTree n=" << n << " insert=" << rb_ins[i] << "µs search=" << rb_srch[i] << "µs\n";
    }
    md << "\n";

    // --- HashMap ---
    md << "## HashMap (Designar::OpenAddressingHashTable<int>) — insert + search\n\n";
    md << "| Estructura | n | insert (µs) | search (µs) |\n";
    md << "|------------|---|-------------|-------------|\n";
    for (size_t i = 0; i < kSizes; ++i) {
        const size_t n = sizes[i];
        auto data = generate_data(n, rng);
        auto queries = generate_queries(n, n, rng);
        Designar::HashMapBench::bench_insert_search(data, queries, reps, hm_ins[i], hm_srch[i]);
        print_row("OpenAddrHash", n, hm_ins[i], hm_srch[i], md);
        std::cout << "OpenAddrHash n=" << n << " insert=" << hm_ins[i] << "µs search=" << hm_srch[i] << "µs\n";
    }
    md << "\n";

    // --- DynHeap ---
    md << "## DynHeap (Designar::DynHeap<int>) — insert + top/pop\n\n";
    md << "| Estructura | n | insert (µs) | extract (µs) |\n";
    md << "|------------|---|-------------|----------------|\n";
    for (size_t i = 0; i < kSizes; ++i) {
        const size_t n = sizes[i];
        auto data = generate_data(n, rng);
        Designar::HeapBench::bench_insert_extract(data, reps, hp_ins[i], hp_ext[i]);
        print_heap_row("DynHeap", n, hp_ins[i], hp_ext[i], md);
        std::cout << "DynHeap n=" << n << " insert=" << hp_ins[i] << "µs extract=" << hp_ext[i] << "µs\n";
    }
    md << "\n";

    // --- AuditLog (dominio) ---
    // 100 000 eventos repartidos en 20 000 paquetes (5 eventos cada uno). El
    // append es O(1) y history() ya esta indexado por codigo, asi que mide
    // eventos del paquete, no el total.
    md << "## AuditLog (dominio) — append + history por paquete\n\n";
    md << "| Eventos | append (µs) | history de un paquete (µs) |\n";
    md << "|---------|-------------|----------------------------|\n";

    const size_t kEvents = 100000;
    const size_t kPackages = kEvents / 5;
    std::vector<std::string> codes(kEvents);
    for (size_t i = 0; i < kEvents; ++i) {
        codes[i] = "PKG-" + std::to_string(i % kPackages);
    }

    double audit_append = 0, audit_history = 0;
    size_t audit_history_total = 0;
    for (int r = 0; r < reps; ++r) {
        nodedispatch::AuditLog log;
        auto t0 = Clock::now();
        for (size_t i = 0; i < kEvents; ++i) {
            nodedispatch::PackageEvent event;
            event.trackingCode = codes[i];
            event.status = nodedispatch::PackageStatus::IN_TRANSIT;
            event.at = static_cast<std::int64_t>(i);
            log.append(event);
        }
        auto t1 = Clock::now();
        for (size_t i = 0; i < kPackages; ++i) {
            audit_history_total += log.history(codes[i]).size();
        }
        auto t2 = Clock::now();
        audit_append += duration<double, std::micro>(t1 - t0).count();
        audit_history += duration<double, std::micro>(t2 - t1).count();
    }
    audit_append /= reps;
    audit_history /= reps;
    md << "| " << kEvents << " | " << std::fixed << std::setprecision(2)
       << audit_append << " | " << audit_history << " |\n\n";
    std::cout << "AuditLog events=" << kEvents << " append=" << audit_append
              << "µs history=" << audit_history << "µs (eventos leidos="
              << audit_history_total << ")\n";

    // --- Metodología ---
    md << "## Metodología\n\n";
    md << "1. **Datos:** enteros `0..n-1` barajados (Fisher-Yates) para insert; consultas aleatorias uniformes en el mismo rango para search.\n";
    md << "2. **Repeticiones:** " << reps << " corridas independientes por tamaño; cada corrida construye la estructura desde cero.\n";
    md << "3. **Mediana:** reduce el efecto de outliers del planificador y del SO; no se usa media.\n";
    md << "4. **Compilación:** build Release; el target añade `-O2 -march=native` en GCC/Clang.\n";
    md << "   `cmake --build build-rel --parallel`.\n";
    md << "5. **Entorno:** una sola hebra, sin sanitizers; no se fija el governor de CPU ni se aísla el núcleo.\n";
    md << "6. **Qué no se mide:** `search` en Heap (no existe), `remove` en Tree/HashMap, iteración, memoria.\n\n";

    md << "## Resumen comparativo (insert + search/extract combinado)\n\n";
    md << "| n | RbTree insert+search | OpenAddrHash insert+search | DynHeap insert+extract |\n";
    md << "|---|---------------------|----------------------------|------------------------|\n";

    for (size_t i = 0; i < kSizes; ++i) {
        md << "| " << sizes[i]
           << " | " << std::fixed << std::setprecision(2) << (rb_ins[i] + rb_srch[i])
           << " | " << (hm_ins[i] + hm_srch[i])
           << " | " << (hp_ins[i] + hp_ext[i]) << " |\n";
    }
    md << "\n";

    md << "---\n";
    md << "*Generado automáticamente por `benchmarks/benchmarks.cpp` (S4.4).*\n";

    std::cout << "\nEscrito docs/benchmarks.md\n";
    return 0;
}