// -----------------------------------------------------------------------------
// NodeDispatch - Modelo de presentacion de la GUI (S4.1)
//
// Adapta la fachada NodeDispatch a la capa grafica: devuelve texto ya en
// espanol y filas listas para dibujar. La GUI nunca ve la fachada ni SFML ve
// tipos del dominio.
//
// El modelo arranca con datos de demostracion y persiste en `nodedispatch.dat`.
// -----------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <array.hpp>

namespace nodedispatch {

class NodeDispatch;  // fachada; se incluye solo en el .cpp

// Acciones sobre un paquete que ya existe.
enum class GuiAction {
    OUT_FOR_DELIVERY,
    DELIVER,
    RETURN,
    CANCEL,
    MARK_PAID
};

// Filas de las tablas de la GUI. Todo viene formateado salvo el importe, que
// se deja en centavos para que quien dibuje decida el formato.
struct ClientRow {
    std::string nationalId;
    std::string firstName;
    std::string lastName;
    std::string phone;
    std::string address;
};

struct AgencyRow {
    std::string id;
    std::string name;
    std::string parentId;
};

struct PackageRow {
    std::string code;
    std::string status;
    std::string payment;
    std::string agency;
    std::string total;  // ya formateado: "1.500,00"
};

struct HistoryRow {
    std::string when;
    std::string status;
    std::string agency;
    std::string note;
};

class GuiModel {
public:
    // Siembra los datos de demostracion. La GUI llama a load() al arrancar.
    GuiModel();
    ~GuiModel();

    // --- Clientes -----------------------------------------------------------
    std::string addClient(const std::string& nationalId,
                          const std::string& firstName,
                          const std::string& lastName,
                          const std::string& phone,
                          const std::string& address);
    // La cedula identifica; no se cambia.
    std::string editClient(const std::string& nationalId,
                           const std::string& firstName,
                           const std::string& lastName,
                           const std::string& phone,
                           const std::string& address);
    Designar::DynArray<ClientRow> clients() const;

    // --- Agencias -----------------------------------------------------------
    std::string addAgency(const std::string& id, const std::string& name,
                          const std::string& parentId);
    // Solo cambia el nombre; la ubicacion se conserva.
    std::string renameAgency(const std::string& id, const std::string& name);
    Designar::DynArray<AgencyRow> agencies() const;
    // Arbol indentado con nombres (raiz incluida).
    std::string agencyTree() const;

    // --- Paquetes -----------------------------------------------------------
    std::string registerPackage(const std::string& trackingCode,
                                const std::string& agencyId,
                                const std::string& senderId,
                                const std::string& receiverId,
                                double weightKg,
                                std::int64_t baseCents,
                                bool isCod,
                                bool homeDelivery,
                                int serviceLevel);
    // Codigo libre del formato ND-AAAAMMDD-NNNNNN (usa generador del nucleo).
    std::string generateTrackingCode();

    // Proximo codigo libre sin consumirlo (la GUI lo muestra y solo avanza al
    // registrar).
    std::string peekTrackingCode();

    Designar::DynArray<PackageRow> packages() const;

    // Escaneo fisico en una sede.
    std::string scan(const std::string& trackingCode,
                     const std::string& agencyId);

    std::string operate(const std::string& trackingCode, GuiAction action);

    // Saca de la cola de la agencia el paquete mas urgente.
    std::string dispatch(const std::string& agencyId);

    // Resumen de una linea; "No existe..." si el codigo no esta.
    std::string track(const std::string& trackingCode) const;
    Designar::DynArray<HistoryRow> history(const std::string& trackingCode) const;

    // --- Reportes -----------------------------------------------------------
    std::string revenue() const;
    Designar::DynArray<std::string> statusCounts() const;
    Designar::DynArray<std::string> agencyTotals() const;

    // --- Persistencia -------------------------------------------------------
    bool save() const;
    bool load();
    // Vuelve al estado semilla original (5 agencias, 3 clientes, 2 paquetes).
    // Descarta cambios no guardados.
    void resetSeed();

    // Acceso de solo lectura a la fachada para la capa de presentacion
    // (demo/animacion). Toda mutacion pasa por un metodo del modelo.
    const NodeDispatch& core() const noexcept { return *app_; }

    GuiModel(const GuiModel&) = delete;
    GuiModel& operator=(const GuiModel&) = delete;
    GuiModel(GuiModel&&) = delete;
    GuiModel& operator=(GuiModel&&) = delete;

private:
    void seed();

    std::unique_ptr<NodeDispatch> app_;  // definido en .cpp para ocultar la fachada
};

} // namespace nodedispatch
