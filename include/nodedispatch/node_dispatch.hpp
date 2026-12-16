#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - Fachada del nucleo (S1.6)
//
// Contrato publico unico del motor. Los 22 metodos son exactamente los del
// SDD 7 y cubren toda la capa de presentacion del SDD 6.7 (CLI) y de la GUI:
//
//   agency add / tree      -> addAgency, findAgency, listDescendants,
//                             listAgencies, renameAgency
//   client add / edit      -> registerClient, findClient, listClients,
//                             updateClient
//   package register       -> registerPackage
//   package track / scan   -> trackPackage, scanPackage, packageHistory
//   package track / pay    -> trackPackage, updatePaymentStatus
//   package dispatch       -> dispatchNextPackage, updatePackageStatus
//   report                 -> packagesAtAgency, packagesByStatus,
//                             totalRevenueCents
//   save / load            -> save, load
//
// Fuente unica de verdad de los datos: el TrackingEngine posee el Package.
// InventoryIndex y PriorityDispatchQueue guardan solo codigos de rastreo, de
// modo que un cambio de estado nunca puede quedar aplicado en un sitio y
// desfasado en otro.
//
// La composicion de los modulos (jerarquia, clientes, tracking, inventario,
// despacho, auditoria y generador de codigos) vive en el bloque privado: los
// tipos ya existen y se guardan por valor, sin punteros ni propiedad manual.
// La fachada no es copiable, y eso es deliberado: duplicarla duplicaria el
// estado del sistema.
//
// Politica de errores (SDD 7): la API publica no lanza excepciones de negocio.
// Las mutaciones devuelven bool; las consultas devuelven std::optional o una
// copia en Designar::DynArray. Nunca se devuelven punteros ni referencias a
// memoria interna: todas las salidas son copias.
// -----------------------------------------------------------------------------

#include <cstdint>
#include <optional>
#include <string>

#include <array.hpp>

#include "nodedispatch/agency.hpp"
#include "nodedispatch/audit_log.hpp"
#include "nodedispatch/client.hpp"
#include "nodedispatch/client_index.hpp"
#include "nodedispatch/dispatch_queue.hpp"
#include "nodedispatch/geographic_hierarchy.hpp"
#include "nodedispatch/inventory_index.hpp"
#include "nodedispatch/package.hpp"
#include "nodedispatch/tracking_code.hpp"
#include "nodedispatch/tracking_engine.hpp"
#include "nodedispatch/types.hpp"

namespace nodedispatch {

class NodeDispatch {
public:
    // --- Jerarquia geografica ----------------------------------------------
    // `parentId` vacio crea la raiz. Rechaza ID vacio, ID duplicado y padre
    // inexistente. La jerarquia es de solo insercion (ver B7).
    bool addAgency(const Agency& agency, const std::string& parentId);

    // Copia de la agencia; nullopt si no existe.
    std::optional<Agency> findAgency(const std::string& id) const;

    // Descendientes en preorden DFS. El nodo consultado no se incluye.
    Designar::DynArray<Agency> listDescendants(const std::string& id) const;

    // Todas las agencias en orden por niveles desde la raiz (la incluye).
    Designar::DynArray<Agency> listAgencies() const;

    // Renombra una agencia y actualiza su ubicacion. No cambia ID ni padre: la
    // jerarquia es de solo insercion.
    bool renameAgency(const std::string& id, const std::string& name,
                      const Address& location);

    // --- Clientes -----------------------------------------------------------
    // Rechaza nationalId duplicado. Habilita la validacion de remitente y
    // destinatario en registerPackage.
    bool registerClient(const Client& client);

    // Copia del cliente; nullopt si no existe.
    std::optional<Client> findClient(const std::string& nationalId) const;

    // Todos los clientes, en orden de insercion del indice.
    Designar::DynArray<Client> listClients() const;

    // Corrige los datos de un cliente ya registrado (nombre, telefono, etc.).
    // La cedula es la clave y no se puede cambiar: false si no existe.
    bool updateClient(const Client& client);

    // --- Paquetes -----------------------------------------------------------
    // Rechaza codigo duplicado, peso <= 0, importe negativo, importe que
    // desbordaria totalCents, estado final (DELIVERED, OUT_FOR_DELIVERY,
    // RETURNED), agencia destino inexistente y cliente no registrado. Normaliza el pago:
    //   PREPAID           => PAID
    //   CASH_ON_DELIVERY  => PENDING
    // Un Package{} por defecto es un estado neutro previo al registro: no es
    // un paquete valido.
    bool registerPackage(const Package& pkg);

    std::optional<Package> trackPackage(const std::string& trackingCode) const;

    // CASH_ON_DELIVERY no puede llegar a DELIVERED mientras el pago siga
    // PENDING: esa transicion se rechaza aqui y en updatePackageStatus.
    bool updatePaymentStatus(const std::string& trackingCode,
                             PaymentStatus status);

    // Valida la transicion contra la tabla del SDD 5.1.
    //   AT_LOCAL_AGENCY -> OUT_FOR_DELIVERY  solo con HOME_DELIVERY
    //   OUT_FOR_DELIVERY -> DELIVERED        exige pago valido (COD => PAID)
    //   REGISTERED -> RETURNED               solo por cancelacion
    bool updatePackageStatus(const std::string& trackingCode,
                             PackageStatus status);

    // Solo desde REGISTERED.
    bool cancelPackage(const std::string& trackingCode);

    // Escaneo fisico en una sede. No salta estados:
    //   REGISTERED   -> IN_TRANSIT ("salio de la sede")
    //   IN_TRANSIT   -> AT_LOCAL_AGENCY si la sede es la destino; si no, deja
    //                   un evento de paso y sigue IN_TRANSIT
    // Cualquier otro estado o una agencia inexistente devuelve false.
    bool scanPackage(const std::string& trackingCode,
                     const std::string& agencyId);

    // Eventos del paquete, del mas antiguo al mas reciente (copia).
    Designar::DynArray<PackageEvent> packageHistory(
        const std::string& trackingCode) const;

    // --- Despacho -----------------------------------------------------------
    // Extrae el paquete mas urgente de la agencia (min-heap por ServiceLevel y
    // desempate FIFO por createdAt), actualiza el estado y el historial, y
    // devuelve la copia. nullopt si la agencia no existe o no tiene paquetes
    // elegibles.
    std::optional<Package> dispatchNextPackage(const std::string& agencyId);

    // --- Consultas y reportes (siempre copias) ------------------------------
    Designar::DynArray<Package> packagesAtAgency(const std::string& agencyId) const;
    Designar::DynArray<Package> packagesByStatus(PackageStatus status) const;

    // Todos los paquetes en una sola pasada (para reportes eficientes).
    Designar::DynArray<Package> allPackages() const;

    // Suma de los importes cobrados, en centavos.
    std::int64_t totalRevenueCents() const;

    // --- Persistencia (SDD 6.6) --------------------------------------------
    // Formato de texto con std::quoted; load() limpia el estado antes de
    // reconstruirlo. Una linea corrupta devuelve false sin abortar.
    bool save(const std::string& path) const;
    bool load(const std::string& path);

    // Genera un codigo de rastreo unico (usa el generador del nucleo).
    std::string generateTrackingCode();

    // Proximo codigo libre sin reservarlo; salta los ya registrados.
    std::string peekTrackingCode();

private:
    GeographicHierarchy agencies_;
    ClientIndex clients_;
    TrackingEngine packages_;
    InventoryIndex inventory_;
    PriorityDispatchQueue queues_;
    AuditLog audit_;
    TrackingCodeGenerator codes_;
};

} // namespace nodedispatch
