#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - TrackingEngine (S2.5)
//
// Fuente unica de verdad de los paquetes: Designar::HashMap<std::string, Package>
// indexado por trackingCode (SDD 6.2). El inventario y la cola de despacho
// guardan solo codigos; el estado real se consulta aqui.
//
//   * Alta: O(1) promedio
//   * Busqueda: O(1) promedio
//   * Cambio de estado: O(1) promedio
//
// Ninguna consulta devuelve punteros ni referencias a memoria interna: `find`
// entrega una copia, igual que `track` en el SDD 6.2. Un puntero al valor del
// mapa quedaria colgando con el primer rehash (que DeSiGNAR hace solo al pasar
// de alpha = 0.75).
//
// El motor no consulta el reloj: `updatedAt` lo fija quien llama (la fachada),
// para que las pruebas sean deterministas. `now` es 0 por defecto: las llamadas
// que no lo pasan (pruebas del modulo) no tocan la marca.
// -----------------------------------------------------------------------------

#include <cstddef>
#include <optional>
#include <string>

#include <array.hpp>
#include <map.hpp>

#include "nodedispatch/package.hpp"
#include "nodedispatch/types.hpp"

namespace nodedispatch {

class TrackingEngine {
public:
    TrackingEngine() = default;
    TrackingEngine(const TrackingEngine&) = delete;
    TrackingEngine& operator=(const TrackingEngine&) = delete;

    // --- Alta y consulta ------------------------------------------------------
    // Rechaza codigo vacio (INVALID_INPUT) y codigo repetido (DUPLICATE).
    OperationResult add(const Package& package);

    // Copia segura del paquete, o nullopt si no existe.
    std::optional<Package> find(const std::string& trackingCode) const;

    bool contains(const std::string& trackingCode) const;

    // --- Cambios de estado ----------------------------------------------------
    // updateStatus aplica la tabla del SDD 5.1 y la regla de entrega del 5.2:
    // las transiciones no listadas se rechazan con INVALID_STATE, y DELIVERED
    // exige pago valido cuando el tipo es CASH_ON_DELIVERY.
    OperationResult updateStatus(const std::string& trackingCode,
                                 PackageStatus status,
                                 std::int64_t now = 0);

    // El SDD no restringe las transiciones de pago mas alla de la regla de
    // entrega; aqui solo se impide tocar un paquete ya entregado o devuelto.
    // Repetir el valor actual es idempotente (OK).
    OperationResult updatePaymentStatus(const std::string& trackingCode,
                                        PaymentStatus status,
                                        std::int64_t now = 0);

    // --- Mantenimiento --------------------------------------------------------
    bool remove(const std::string& trackingCode);

    std::size_t size() const;

    void clear();

    // Todos los paquetes, en orden de insercion del mapa. Lo usa la fachada
    // para agregados (ingresos, reportes) que no se pueden responder por
    // indice.
    Designar::DynArray<Package> all() const;

    // Paquetes con ese estado, en orden de insercion del mapa (no ordenado).
    // La fachada ordena o filtra lo que necesite (S3.8).
    Designar::DynArray<Package> byStatus(PackageStatus status) const;

private:
    Designar::HashMap<std::string, Package> index_;
};

// true si la transicion from -> to esta permitida por el SDD 5.1, con
// independencia del pago. Se expone para que la fachada y las pruebas usen la
// misma tabla en vez de duplicarla.
bool isTransitionAllowed(PackageStatus from, PackageStatus to);

// Regla completa del SDD 5.1 y 5.2 en una sola funcion: la tabla de estados
// mas las dos condiciones que dependen del paquete.
//   * AT_LOCAL_AGENCY -> OUT_FOR_DELIVERY solo con HOME_DELIVERY
//   * -> DELIVERED exige pago en estado PAID (los prepagos ya nacen PAID)
// updateStatus delega aqui, y la fachada y las pruebas usan el mismo criterio.
bool canTransition(PackageStatus from, PackageStatus to,
                   PaymentStatus paymentStatus, DeliveryMethod deliveryMethod);

} // namespace nodedispatch
