#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - Reportes y totales (S4.3)
//
// Capa de solo lectura sobre la fachada. No añade metodos al contrato: agrega
// lo que ya exponen `packagesByStatus`, `packagesAtAgency` y
// `totalRevenueCents`, y devuelve copias en `Designar::DynArray`.
//
// Cuatro reportes:
//   1. paquetes por estado
//   2. paquetes por agencia destino, con entregados e ingresos
//   3. ingresos totales en centavos
//   4. entregas a domicilio completadas
// -----------------------------------------------------------------------------

#include <cstddef>
#include <cstdint>
#include <string>

#include <array.hpp>

#include "nodedispatch/node_dispatch.hpp"
#include "nodedispatch/types.hpp"

namespace nodedispatch {

struct AgencyTotals {
    std::string agencyId;
    std::size_t packages = 0;       // paquetes dirigidos a esa agencia
    std::size_t delivered = 0;      // de esos, entregados
    std::int64_t revenueCents = 0;  // cobrado de esos
};

class Reports {
public:
    explicit Reports(const NodeDispatch& app) : app_(app) {}

    // 1. Cuantos paquetes hay en cada estado.
    std::size_t countByStatus(PackageStatus status) const;

    // 2. Totales por agencia destino, ordenados por id.
    Designar::DynArray<AgencyTotals> byAgency() const;

    // 3. Ingresos cobrados (delega en la fachada: una sola formula).
    std::int64_t revenueCents() const;

    // 4. Entregas a domicilio completadas.
    std::size_t homeDeliveries() const;

private:
    const NodeDispatch& app_;
};

} // namespace nodedispatch
