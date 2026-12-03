// -----------------------------------------------------------------------------
// NodeDispatch - Modelo de presentacion para la demo SFML (S4.1)
//
// Expone un subconjunto de la fachada NodeDispatch con tipos de retorno
// amigables para la capa grafica (std::string, bool). No incluye SFML,
// STL ni punto flotante en la cabecera: solo <string>, <optional> y
// <cstdint>. SFML solo ve strings ya formateados.
// -----------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace nodedispatch {

class NodeDispatch;  // fachada; se incluye solo en el .cpp

class GuiModel {
public:
    // Crea una instancia con datos de demostracion: 5 agencias, 2 clientes,
    // 2 paquetes (uno PREPAID y otro COD HOME).
    GuiModel();

    // --- Pantalla 1: Registrar -----------------------------------------------
    // Registra remitente y destinatario (si no existen) y el paquete.
    // Devuelve mensaje de exito ("OK <codigo>") o motivo del rechazo.
    std::string registerPackage(std::string trackingCode,
                                std::string agencyId,
                                std::string senderId,
                                std::string receiverId,
                                std::int64_t baseCents,
                                bool isCod,
                                bool homeDelivery,
                                int serviceLevel);

    // --- Pantalla 2: Rastrear ------------------------------------------------
    // Devuelve una linea legible: estado, pago, agencia, totalCents.
    // Si el codigo no existe, devuelve mensaje de error (sin lanzar).
    std::string track(const std::string& trackingCode) const;

    // --- Pantalla 3: Despachar -----------------------------------------------
    // Llama a dispatchNextPackage y describe el resultado.
    std::string dispatch(const std::string& agencyId);

    // --- Pantalla 4: Reportes ------------------------------------------------
    std::string revenueReport() const;
    std::string statusReport() const;
    std::string agencyReport(const std::string& agencyId) const;

    // --- Arbol de agencias (para Despachar) ----------------------------------
    // Arbol indentado con nombres, sin depthOf (usa findAgency + parentId).
    std::string agencyTree() const;

    ~GuiModel();

    // Posee un NodeDispatch con new: copiar o mover duplicaria el puntero y
    // provocaria un doble delete.
    GuiModel(const GuiModel&) = delete;
    GuiModel& operator=(const GuiModel&) = delete;
    GuiModel(GuiModel&&) = delete;
    GuiModel& operator=(GuiModel&&) = delete;

private:
    NodeDispatch* app_;  // definido en .cpp para ocultar la fachada
};

} // namespace nodedispatch
