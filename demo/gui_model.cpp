// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion del modelo de presentacion (S4.1)
// -----------------------------------------------------------------------------

#include "gui_model.hpp"

#include "nodedispatch/node_dispatch.hpp"
#include "nodedispatch/agency.hpp"
#include "nodedispatch/client.hpp"
#include "nodedispatch/package.hpp"
#include "nodedispatch/reports.hpp"
#include "nodedispatch/types.hpp"

#include <array>
#include <sstream>
#include <string>

namespace nodedispatch {

namespace {

// Helpers para enum -> string (no hay nameOf en la fachada).
constexpr const char* nameOf(PackageStatus s) noexcept {
    switch (s) {
        case PackageStatus::REGISTERED:      return "REGISTERED";
        case PackageStatus::IN_TRANSIT:      return "IN_TRANSIT";
        case PackageStatus::AT_LOCAL_AGENCY: return "AT_LOCAL_AGENCY";
        case PackageStatus::OUT_FOR_DELIVERY: return "OUT_FOR_DELIVERY";
        case PackageStatus::DELIVERED:       return "DELIVERED";
        case PackageStatus::RETURNED:        return "RETURNED";
    }
    return "UNKNOWN";
}

constexpr const char* nameOf(PaymentStatus s) noexcept {
    switch (s) {
        case PaymentStatus::PENDING: return "PENDING";
        case PaymentStatus::PAID:    return "PAID";
        case PaymentStatus::FAILED:  return "FAILED";
    }
    return "UNKNOWN";
}

constexpr const char* nameOf(DeliveryMethod m) noexcept {
    switch (m) {
        case DeliveryMethod::AGENCY_PICKUP: return "AGENCY_PICKUP";
        case DeliveryMethod::HOME_DELIVERY: return "HOME_DELIVERY";
    }
    return "UNKNOWN";
}

constexpr const char* nameOf(ServiceLevel l) noexcept {
    switch (l) {
        case ServiceLevel::EXPRESS_24H: return "EXPRESS_24H";
        case ServiceLevel::PRIORITY:    return "PRIORITY";
        case ServiceLevel::STANDARD:    return "STANDARD";
    }
    return "UNKNOWN";
}

// Indentacion usando findAgency + parentId (no depthOf, no en la fachada).
std::string indentForAgency(NodeDispatch& app, const std::string& id) {
    std::string current = id;
    int depth = 0;
    while (!current.empty()) {
        const std::optional<Agency> ag = app.findAgency(current);
        if (!ag.has_value()) break;
        current = ag->parentId;
        if (!current.empty()) ++depth;
    }
    return std::string(static_cast<std::size_t>(depth) * 2, ' ');
}

} // namespace

GuiModel::GuiModel() {
    app_ = new NodeDispatch();

    // 5 agencias (misma semilla que la demo original).
    const struct Seed { const char* id; const char* name; const char* parent; } seeds[5] = {
        {"AG-CCS", "Caracas", ""},
        {"AG-CCS-CH", "Chacao", "AG-CCS"},
        {"AG-CCS-BA", "Baruta", "AG-CCS"},
        {"AG-CCS-BA-CF", "El Cafetal", "AG-CCS-BA"},
        {"AG-VAL", "Valencia", "AG-CCS"}
    };
    for (const auto& s : seeds) {
        Agency a;
        a.id = s.id;
        a.name = s.name;
        a.parentId = s.parent;
        a.location.state = "Miranda";
        a.location.city = s.name;
        a.location.exactAddress = std::string("Sede ") + s.name;
        a.location.postalCode = "1000";
        app_->addAgency(a, a.parentId);
    }

    // 2 clientes (registerClient devuelve false si ya existen, no falla).
    Client c1; c1.nationalId = "V-1"; c1.firstName = "Ana"; c1.lastName = "Perez";
    c1.phone = "0412-0000001";
    c1.address.state = "Miranda"; c1.address.city = "Caracas";
    c1.address.exactAddress = "Calle 1"; c1.address.postalCode = "1010";
    app_->registerClient(c1);

    Client c2; c2.nationalId = "V-2"; c2.firstName = "Luis"; c2.lastName = "Gomez";
    c2.phone = "0412-0000002";
    c2.address.state = "Miranda"; c2.address.city = "Chacao";
    c2.address.exactAddress = "Av 2"; c2.address.postalCode = "1020";
    app_->registerClient(c2);

    // Paquete PREPAID -> PAID, AGENCY, EXPRESS (1500 centavos).
    Package p1;
    p1.trackingCode = "ND-2026000001";
    p1.senderId = "V-1"; p1.receiverId = "V-2";
    p1.targetAgencyId = "AG-CCS-CH";
    p1.weightKg = 1.5;
    p1.baseCents = 1500;
    p1.paymentType = PaymentType::PREPAID;
    p1.deliveryMethod = DeliveryMethod::AGENCY_PICKUP;
    p1.serviceLevel = ServiceLevel::EXPRESS_24H;
    p1.status = PackageStatus::AT_LOCAL_AGENCY; // ya en destino: entra en la cola
    app_->registerPackage(p1);

    // Paquete COD HOME -> PENDING, PRIORITY (2000 + 300 recargo).
    Package p2;
    p2.trackingCode = "ND-2026000002";
    p2.senderId = "V-1"; p2.receiverId = "V-2";
    p2.targetAgencyId = "AG-CCS-CH";
    p2.weightKg = 2.0;
    p2.baseCents = 2000;
    p2.paymentType = PaymentType::CASH_ON_DELIVERY;
    p2.deliveryMethod = DeliveryMethod::HOME_DELIVERY;
    p2.serviceLevel = ServiceLevel::PRIORITY;
    p2.deliverySurchargeCents = 300;              // recargo de ultima milla
    p2.status = PackageStatus::AT_LOCAL_AGENCY;   // ya en destino: entra en la cola
    app_->registerPackage(p2);
}

GuiModel::~GuiModel() {
    delete app_;
}

std::string GuiModel::registerPackage(std::string trackingCode,
                                      std::string agencyId,
                                      std::string senderId,
                                      std::string receiverId,
                                      std::int64_t baseCents,
                                      bool isCod,
                                      bool homeDelivery,
                                      int serviceLevel) {
    // ServiceLevel vale 1/2/3 y es invariante de DispatchCmp: no se castea a
    // ciegas un entero arbitrario.
    if (serviceLevel < 1 || serviceLevel > 3) {
        return "ERROR: nivel de servicio invalido (1=EXPRESS, 2=PRIORITY, 3=STANDARD)";
    }

    // Registra remitente/destinatario si no existen (registerClient ignora duplicados).
    Client s; s.nationalId = senderId;
    s.firstName = "Remitente"; s.lastName = senderId;
    s.phone = "000-0000000";
    s.address.state = "Miranda"; s.address.city = "Caracas";
    s.address.exactAddress = "Sede"; s.address.postalCode = "1000";
    app_->registerClient(s);

    Client r; r.nationalId = receiverId;
    r.firstName = "Destinatario"; r.lastName = receiverId;
    r.phone = "000-0000000";
    r.address.state = "Miranda"; r.address.city = "Caracas";
    r.address.exactAddress = "Sede"; r.address.postalCode = "1000";
    app_->registerClient(r);

    Package pkg;
    pkg.trackingCode = trackingCode;
    pkg.senderId = senderId;
    pkg.receiverId = receiverId;
    pkg.targetAgencyId = agencyId;
    pkg.weightKg = 1.0;
    pkg.baseCents = baseCents;
    pkg.paymentType = isCod ? PaymentType::CASH_ON_DELIVERY : PaymentType::PREPAID;
    pkg.deliveryMethod = homeDelivery ? DeliveryMethod::HOME_DELIVERY : DeliveryMethod::AGENCY_PICKUP;
    // El recargo de ultima milla es politica de presentacion (igual que en la CLI).
    pkg.deliverySurchargeCents = homeDelivery ? 300 : 0;
    pkg.serviceLevel = static_cast<ServiceLevel>(serviceLevel);

    if (app_->registerPackage(pkg)) {
        return "OK " + trackingCode;
    }
    return "ERROR registro fallido";
}

std::string GuiModel::track(const std::string& trackingCode) const {
    const std::optional<Package> pkg = app_->trackPackage(trackingCode);
    if (!pkg.has_value()) {
        return "ERROR: codigo no encontrado";
    }
    std::ostringstream out;
    out << "codigo=" << pkg->trackingCode
        << " estado=" << nameOf(pkg->status)
        << " pago=" << nameOf(pkg->paymentStatus)
        << " agencia=" << pkg->targetAgencyId
        << " totalCents=" << totalCents(*pkg);
    return out.str();
}

std::string GuiModel::dispatch(const std::string& agencyId) {
    const std::optional<Package> pkg = app_->dispatchNextPackage(agencyId);
    if (!pkg.has_value()) {
        return "ERROR: no hay paquetes despachables en " + agencyId;
    }
    std::ostringstream out;
    out << "DESPACHADO " << pkg->trackingCode
        << " estado=" << nameOf(pkg->status)
        << " pago=" << nameOf(pkg->paymentStatus);
    return out.str();
}

std::string GuiModel::revenueReport() const {
    std::ostringstream out;
    out << "ingresosCents=" << app_->totalRevenueCents();
    return out.str();
}

std::string GuiModel::statusReport() const {
    std::ostringstream out;
    const PackageStatus statuses[6] = {
        PackageStatus::REGISTERED, PackageStatus::IN_TRANSIT,
        PackageStatus::AT_LOCAL_AGENCY, PackageStatus::OUT_FOR_DELIVERY,
        PackageStatus::DELIVERED, PackageStatus::RETURNED
    };
    for (const auto st : statuses) {
        const Designar::DynArray<Package> pkgs = app_->packagesByStatus(st);
        out << nameOf(st) << "=" << pkgs.size() << ' ';
    }
    return out.str();
}

std::string GuiModel::agencyReport(const std::string& agencyId) const {
    // `packagesAtAgency` devuelve solo el inventario (lo que está físicamente
    // en la agencia); un paquete entregado sale de ahí y el conteo quedaría
    // siempre en 0. El total histórico y los entregados salen del reporte por
    // agencia de la fachada, que recorre todos los estados.
    const Reports reports(*app_);
    const Designar::DynArray<AgencyTotals> totals = reports.byAgency();

    std::size_t total = 0;
    std::size_t delivered = 0;
    for (std::size_t i = 0; i < totals.size(); ++i) {
        if (totals[i].agencyId == agencyId) {
            total = totals[i].packages;
            delivered = totals[i].delivered;
            break;
        }
    }

    std::ostringstream out;
    out << "agencia=" << agencyId << " total=" << total << " entregados=" << delivered;
    return out.str();
}

std::string GuiModel::agencyTree() const {
    const std::optional<Agency> root = app_->findAgency("AG-CCS");
    if (!root.has_value()) return "(sin raiz)";

    const Designar::DynArray<Agency> descendants = app_->listDescendants("AG-CCS");
    std::ostringstream out;
    out << root->name << '\n';
    for (std::size_t i = 0; i < descendants.size(); ++i) {
        out << indentForAgency(*app_, descendants[i].id) << descendants[i].name << '\n';
    }
    return out.str();
}

} // namespace nodedispatch
