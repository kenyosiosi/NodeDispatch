#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - AuditLog (S2.10)
//
// Historial de eventos de los paquetes sobre Designar::DLList<PackageEvent>
// (SDD 6.5). Inserción al final O(1); recorrido O(n).
//
// Índice secundario por trackingCode para consultas rápidas O(eventos del paquete)
// en lugar de O(total eventos). El índice guarda punteros a nodos de la DLList
// global; al hacer clear() se invalida todo junto.
// -----------------------------------------------------------------------------

#include <cstddef>
#include <string>

#include <array.hpp>
#include <list.hpp>
#include <map.hpp>

#include "nodedispatch/package.hpp"
#include "nodedispatch/types.hpp"

namespace nodedispatch {

class AuditLog {
public:
    AuditLog() = default;
    AuditLog(const AuditLog&) = delete;
    AuditLog& operator=(const AuditLog&) = delete;

    // Rechaza un evento sin codigo (INVALID_INPUT). El evento se copia.
    OperationResult append(const PackageEvent& event);

    // Eventos del paquete, del mas antiguo al mas reciente.
    Designar::DynArray<PackageEvent> history(const std::string& trackingCode) const;

    // Numero de eventos de ese paquete.
    std::size_t count(const std::string& trackingCode) const;

    std::size_t size() const;

    // Todos los eventos, del mas antiguo al mas reciente. Lo usa el snapshot
    // (S4.2) para reconstruir el historial.
    Designar::DynArray<PackageEvent> all() const;

    void clear();

private:
    Designar::DLList<PackageEvent> events_;
    // Índice: trackingCode -> lista de punteros a nodos de events_ (en orden de inserción).
    Designar::HashMap<std::string, Designar::DynArray<const PackageEvent*>> index_;
};

} // namespace nodedispatch
