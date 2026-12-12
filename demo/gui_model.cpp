// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion del modelo de presentacion (S4.1)
//
// Traduce la fachada a texto en espanol y filas de tabla. No decide reglas de
// negocio: solo explica el rechazo de la fachada con un mensaje util.
// -----------------------------------------------------------------------------

#include "gui_model.hpp"

#include <algorithm>
#include <cstddef>
#include <ctime>
#include <iomanip>
#include <locale>
#include <memory>
#include <random>
#include <sstream>
#include <string>

#include "nodedispatch/agency.hpp"
#include "nodedispatch/client.hpp"
#include "nodedispatch/node_dispatch.hpp"
#include "nodedispatch/package.hpp"
#include "nodedispatch/reports.hpp"
#include "nodedispatch/types.hpp"

namespace nodedispatch {

namespace {

const char* kSnapshotPath = "nodedispatch.dat";

// Tope de paquetes de demo: con mas, la animacion deja de ser legible.
constexpr std::size_t kDemoPackageCap = 240;

const char* statusName(PackageStatus status) noexcept
{
    switch (status)
    {
    case PackageStatus::REGISTERED:
        return "Registrado";
    case PackageStatus::IN_TRANSIT:
        return "En transito";
    case PackageStatus::AT_LOCAL_AGENCY:
        return "En agencia";
    case PackageStatus::OUT_FOR_DELIVERY:
        return "En reparto";
    case PackageStatus::DELIVERED:
        return "Entregado";
    case PackageStatus::RETURNED:
        return "Devuelto";
    }
    return "Desconocido";
}

const char* paymentName(PaymentStatus status) noexcept
{
    switch (status)
    {
    case PaymentStatus::PENDING:
        return "Pago pendiente";
    case PaymentStatus::PAID:
        return "Pagado";
    case PaymentStatus::FAILED:
        return "Pago fallido";
    }
    return "Pago desconocido";
}

const char* deliveryName(DeliveryMethod method) noexcept
{
    switch (method)
    {
    case DeliveryMethod::AGENCY_PICKUP:
        return "Retiro en agencia";
    case DeliveryMethod::HOME_DELIVERY:
        return "Domicilio";
    }
    return "Desconocido";
}

const char* levelName(ServiceLevel level) noexcept
{
    switch (level)
    {
    case ServiceLevel::EXPRESS_24H:
        return "EXPRESS 24h";
    case ServiceLevel::PRIORITY:
        return "Prioridad";
    case ServiceLevel::STANDARD:
        return "Estandar";
    }
    return "Desconocido";
}

// Centavos -> "1.500,00". Sin punto flotante: es dinero.
// El valor absoluto evita el desbordamiento de INT64_MIN: -(INT64_MIN) no cabe
// en int64_t, pero -(INT64_MIN + 1) si, y se le suma el 1 restante.
std::string money(std::int64_t cents)
{
    const bool negative = cents < 0;
    const std::uint64_t absolute =
        negative ? static_cast<std::uint64_t>(-(cents + 1)) + 1
                 : static_cast<std::uint64_t>(cents);

    const std::uint64_t whole = absolute / 100;
    const std::uint64_t decimals = absolute % 100;

    std::string digits = std::to_string(whole);
    std::string grouped;
    for (std::size_t i = 0; i < digits.size(); ++i)
    {
        if (i > 0 && (digits.size() - i) % 3 == 0)
        {
            grouped += '.';
        }
        grouped += digits[i];
    }

    std::ostringstream out;
    if (negative)
    {
        out << '-';
    }
    out << grouped << ',' << std::setw(2) << std::setfill('0') << decimals;
    return out.str();
}

// localtime_r no existe en MSVC; localtime_s tiene los argumentos al reves.
void toLocalTime(std::time_t when, std::tm& out)
{
#if defined(_WIN32)
    localtime_s(&out, &when);
#else
    localtime_r(&when, &out);
#endif
}

std::string timestamp(std::int64_t seconds)
{
    std::time_t when = static_cast<std::time_t>(seconds);
    std::tm local{};
    toLocalTime(when, local);

    char buffer[32];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d %H:%M", &local);
    return buffer;
}

std::string weightText(double weightKg)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.setf(std::ios::fixed);
    out.precision(1);
    out << weightKg;
    return out.str();
}

bool lessByCode(const PackageRow& a, const PackageRow& b)
{
    return a.code < b.code;
}

Client makeClient(const std::string& nationalId, const std::string& first,
                  const std::string& last, const std::string& phone,
                  const std::string& address)
{
    Client client;
    client.nationalId = nationalId;
    client.firstName = first;
    client.lastName = last;
    client.phone = phone;
    client.address.exactAddress = address;
    return client;
}

} // namespace

GuiModel::GuiModel() : app_(std::make_unique<NodeDispatch>())
{
    seed();
}

GuiModel::~GuiModel() = default;

// --- Semilla ----------------------------------------------------------------

void GuiModel::seed()
{
    const struct AgencySeed
    {
        const char* id;
        const char* name;
        const char* parent;
    } agencies[5] = {{"AG-CCS", "Caracas", ""},
                     {"AG-CCS-CH", "Chacao", "AG-CCS"},
                     {"AG-CCS-BA", "Baruta", "AG-CCS"},
                     {"AG-CCS-BA-CF", "El Cafetal", "AG-CCS-BA"},
                     {"AG-VAL", "Valencia", "AG-CCS"}};

    for (const AgencySeed& seed : agencies)
    {
        Agency agency;
        agency.id = seed.id;
        agency.name = seed.name;
        agency.parentId = seed.parent;
        agency.location.state = "Miranda";
        agency.location.city = seed.name;
        agency.location.exactAddress = std::string("Sede ") + seed.name;
        agency.location.postalCode = "1000";
        app_->addAgency(agency, seed.parent);
    }

    app_->registerClient(makeClient("V-1", "Ana", "Perez", "0412-0000001",
                                    "Calle 1, Caracas"));
    app_->registerClient(makeClient("V-2", "Luis", "Gomez", "0412-0000002",
                                    "Av 2, Chacao"));
    app_->registerClient(makeClient("V-3", "Marta", "Rivas", "0412-0000003",
                                    "Calle 3, Baruta"));

    // Un prepago ya en destino y un cobro destino a domicilio sin pagar.
    Package prepaid;
    prepaid.trackingCode = "ND-2026000001";
    prepaid.senderId = "V-1";
    prepaid.receiverId = "V-2";
    prepaid.targetAgencyId = "AG-CCS-CH";
    prepaid.weightKg = 1.5;
    prepaid.baseCents = 1500;
    prepaid.paymentType = PaymentType::PREPAID;
    prepaid.deliveryMethod = DeliveryMethod::AGENCY_PICKUP;
    prepaid.serviceLevel = ServiceLevel::EXPRESS_24H;
    prepaid.status = PackageStatus::AT_LOCAL_AGENCY;
    app_->registerPackage(prepaid);

    Package cash;
    cash.trackingCode = "ND-2026000002";
    cash.senderId = "V-1";
    cash.receiverId = "V-3";
    cash.targetAgencyId = "AG-CCS-CH";
    cash.weightKg = 2.0;
    cash.baseCents = 2000;
    cash.deliverySurchargeCents = 300;
    cash.paymentType = PaymentType::CASH_ON_DELIVERY;
    cash.deliveryMethod = DeliveryMethod::HOME_DELIVERY;
    cash.serviceLevel = ServiceLevel::PRIORITY;
    cash.status = PackageStatus::AT_LOCAL_AGENCY;
    app_->registerPackage(cash);
}

std::size_t GuiModel::seedRandomPackages(std::size_t count)
{
    const Designar::DynArray<Client> clients = app_->listClients();
    // levelOrder: el primer elemento es la raiz, origen del primer escaneo.
    const Designar::DynArray<Agency> agencies = app_->listAgencies();

    if (clients.size() < 2 || agencies.is_empty())
    {
        return 0;
    }

    const std::size_t current = app_->allPackages().size();
    if (current >= kDemoPackageCap)
    {
        return 0;
    }
    count = std::min(count, kDemoPackageCap - current);

    const std::string originId = agencies[0].id;

    // Una sola semilla por proceso: dos pulsaciones seguidas no repiten la
    // misma secuencia de decisiones.
    static std::mt19937 rng(static_cast<unsigned>(std::time(nullptr)));
    std::uniform_int_distribution<int> distClient(
        0, static_cast<int>(clients.size()) - 1);
    std::uniform_int_distribution<int> distAgency(
        0, static_cast<int>(agencies.size()) - 1);
    std::uniform_int_distribution<int> distLevel(1, 3);
    std::uniform_int_distribution<int> distBool(0, 1);
    std::uniform_int_distribution<int> distWeightGrams(500, 5000);
    std::uniform_int_distribution<int> distBaseCents(500, 5000);

    std::size_t added = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        Package package;
        package.trackingCode = app_->generateTrackingCode();
        package.senderId = clients[distClient(rng)].nationalId;
        package.receiverId = clients[distClient(rng)].nationalId;
        package.targetAgencyId = agencies[distAgency(rng)].id;
        package.weightKg = distWeightGrams(rng) / 1000.0; // gramos a kg
        package.baseCents = distBaseCents(rng);
        package.deliverySurchargeCents = distBool(rng) ? 300 : 0;
        package.paymentType = distBool(rng) ? PaymentType::CASH_ON_DELIVERY
                                            : PaymentType::PREPAID;
        package.deliveryMethod = package.deliverySurchargeCents > 0
                                     ? DeliveryMethod::HOME_DELIVERY
                                     : DeliveryMethod::AGENCY_PICKUP;
        package.serviceLevel = static_cast<ServiceLevel>(distLevel(rng));

        if (!app_->registerPackage(package))
        {
            continue; // un alta rechazada no se cuenta
        }

        ++added;

        if (i % 3 == 0)
        {
            // Un tercio del lote nace en su agencia destino para que Despachar
            // tenga material sin esperar a los escaneos.
            app_->scanPackage(package.trackingCode, originId);
            app_->updatePackageStatus(package.trackingCode,
                                      PackageStatus::AT_LOCAL_AGENCY);
        }
        else if (distBool(rng))
        {
            app_->scanPackage(package.trackingCode, originId);
        }
    }

    return added;
}

// --- Clientes ---------------------------------------------------------------

std::string GuiModel::addClient(const std::string& nationalId,
                                const std::string& firstName,
                                const std::string& lastName,
                                const std::string& phone,
                                const std::string& address)
{
    if (nationalId.empty() || firstName.empty())
    {
        return "ERROR: cedula y nombre son obligatorios";
    }

    if (!app_->registerClient(
            makeClient(nationalId, firstName, lastName, phone, address)))
    {
        return "ERROR: la cedula " + nationalId + " ya existe; usa Guardar cambios";
    }

    return "OK: cliente " + nationalId + " registrado";
}

std::string GuiModel::editClient(const std::string& nationalId,
                                 const std::string& firstName,
                                 const std::string& lastName,
                                 const std::string& phone,
                                 const std::string& address)
{
    if (nationalId.empty())
    {
        return "ERROR: selecciona un cliente de la lista";
    }

    if (!app_->updateClient(
            makeClient(nationalId, firstName, lastName, phone, address)))
    {
        return "ERROR: no existe el cliente " + nationalId;
    }

    return "OK: cliente " + nationalId + " actualizado";
}

Designar::DynArray<ClientRow> GuiModel::clients() const
{
    Designar::DynArray<ClientRow> rows;
    const Designar::DynArray<Client> all = app_->listClients();

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        ClientRow row;
        row.nationalId = all[i].nationalId;
        row.firstName = all[i].firstName;
        row.lastName = all[i].lastName;
        row.phone = all[i].phone;
        row.address = all[i].address.exactAddress;
        rows.append(row);
    }

    std::sort(rows.begin(), rows.end(),
              [](const ClientRow& a, const ClientRow& b) {
                  return a.nationalId < b.nationalId;
              });
    return rows;
}

// --- Agencias ---------------------------------------------------------------

std::string GuiModel::addAgency(const std::string& id, const std::string& name,
                                const std::string& parentId)
{
    if (id.empty() || name.empty())
    {
        return "ERROR: id y nombre son obligatorios";
    }

    Agency agency;
    agency.id = id;
    agency.name = name;
    agency.location.exactAddress = name;

    if (!app_->addAgency(agency, parentId))
    {
        if (parentId.empty() && app_->listAgencies().size() > 0)
        {
            return "ERROR: ya existe una agencia raiz; escribe el id del padre";
        }
        return "ERROR: id repetido o padre inexistente";
    }

    return "OK: agencia " + id + " creada";
}

std::string GuiModel::renameAgency(const std::string& id,
                                   const std::string& name)
{
    if (id.empty() || name.empty())
    {
        return "ERROR: selecciona una agencia y escribe el nombre nuevo";
    }

    const std::optional<Agency> current = app_->findAgency(id);
    if (!current.has_value())
    {
        return "ERROR: no existe la agencia " + id;
    }

    if (!app_->renameAgency(id, name, current->location))
    {
        return "ERROR: no se pudo renombrar " + id;
    }

    return "OK: agencia " + id + " ahora se llama " + name;
}

Designar::DynArray<AgencyRow> GuiModel::agencies() const
{
    Designar::DynArray<AgencyRow> rows;
    const Designar::DynArray<Agency> all = app_->listAgencies();

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        AgencyRow row;
        row.id = all[i].id;
        row.name = all[i].name;
        row.parentId = all[i].parentId;
        rows.append(row);
    }

    return rows;
}

std::string GuiModel::agencyTree() const
{
    const Designar::DynArray<Agency> all = app_->listAgencies();
    std::ostringstream out;

    // Cache de profundidades: una sola pasada O(N) en lugar de O(N * depth).
    Designar::HashMap<std::string, std::size_t> depthCache;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const Agency& agency = all[i];
        std::size_t depth = 0;
        std::string parent = agency.parentId;
        while (!parent.empty())
        {
            auto* it = depthCache.search(parent);
            if (it != nullptr)
            {
                depth += *it + 1; // +1 por el salto al padre
                break;
            }
            ++depth;
            const std::optional<Agency> up = app_->findAgency(parent);
            if (!up.has_value())
            {
                break;
            }
            parent = up->parentId;
        }
        depthCache.insert(agency.id, depth);
    }

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        std::size_t depth = 0;
        auto* it = depthCache.search(all[i].id);
        if (it != nullptr)
        {
            depth = *it;
        }
        out << std::string(depth * 2, ' ') << all[i].name << '\n';
    }

    return out.str();
}

// --- Paquetes ---------------------------------------------------------------

std::string GuiModel::generateTrackingCode()
{
    return app_->generateTrackingCode();
}

std::string GuiModel::registerPackage(const std::string& trackingCode,
                                      const std::string& agencyId,
                                      const std::string& senderId,
                                      const std::string& receiverId,
                                      double weightKg,
                                      std::int64_t baseCents,
                                      bool isCod,
                                      bool homeDelivery,
                                      int serviceLevel)
{
    if (trackingCode.empty())
    {
        return "ERROR: genera o escribe un codigo de rastreo";
    }

    if (weightKg <= 0.0)
    {
        return "ERROR: el peso debe ser mayor que cero";
    }

    if (serviceLevel < 1 || serviceLevel > 3)
    {
        return "ERROR: nivel invalido (1=EXPRESS, 2=PRIORIDAD, 3=ESTANDAR)";
    }

    if (!app_->findClient(senderId).has_value())
    {
        return "ERROR: no existe el remitente " + senderId +
               "; crealo en Clientes";
    }

    if (!app_->findClient(receiverId).has_value())
    {
        return "ERROR: no existe el destinatario " + receiverId +
               "; crealo en Clientes";
    }

    Package package;
    package.trackingCode = trackingCode;
    package.senderId = senderId;
    package.receiverId = receiverId;
    package.targetAgencyId = agencyId;
    package.weightKg = weightKg;
    package.baseCents = baseCents;
    package.paymentType =
        isCod ? PaymentType::CASH_ON_DELIVERY : PaymentType::PREPAID;
    package.deliveryMethod =
        homeDelivery ? DeliveryMethod::HOME_DELIVERY
                     : DeliveryMethod::AGENCY_PICKUP;
    package.deliverySurchargeCents = homeDelivery ? 300 : 0;
    package.serviceLevel = static_cast<ServiceLevel>(serviceLevel);

    if (!app_->registerPackage(package))
    {
        return "ERROR: codigo repetido, agencia inexistente o importe invalido";
    }

    return "OK: " + trackingCode + " registrado";
}

Designar::DynArray<PackageRow> GuiModel::packages() const
{
    const PackageStatus statuses[6] = {
        PackageStatus::REGISTERED,        PackageStatus::IN_TRANSIT,
        PackageStatus::AT_LOCAL_AGENCY,   PackageStatus::OUT_FOR_DELIVERY,
        PackageStatus::DELIVERED,         PackageStatus::RETURNED};

    Designar::DynArray<PackageRow> rows;

    for (const PackageStatus status : statuses)
    {
        const Designar::DynArray<Package> group = app_->packagesByStatus(status);
        for (std::size_t i = 0; i < group.size(); ++i)
        {
            PackageRow row;
            row.code = group[i].trackingCode;
            row.status = statusName(group[i].status);
            row.payment = paymentName(group[i].paymentStatus);
            row.agency = group[i].targetAgencyId;
            row.total = money(totalCents(group[i]));
            rows.append(row);
        }
    }

    std::sort(rows.begin(), rows.end(), lessByCode);
    return rows;
}

std::string GuiModel::scan(const std::string& trackingCode,
                           const std::string& agencyId)
{
    const std::optional<Package> before = app_->trackPackage(trackingCode);
    if (!before.has_value())
    {
        return "ERROR: no existe el codigo " + trackingCode;
    }

    const PackageStatus previous = before->status;
    const bool destination = agencyId == before->targetAgencyId;

    if (!app_->scanPackage(trackingCode, agencyId))
    {
        return std::string("ERROR: no se puede escanear en ") + statusName(previous);
    }

    if (previous == PackageStatus::REGISTERED)
    {
        return "OK: " + trackingCode + " salio de " + agencyId;
    }

    if (destination)
    {
        return "OK: " + trackingCode + " llego a " + agencyId;
    }

    return "OK: " + trackingCode + " paso por " + agencyId;
}

std::string GuiModel::operate(const std::string& trackingCode,
                              GuiAction action)
{
    const std::optional<Package> package = app_->trackPackage(trackingCode);
    if (!package.has_value())
    {
        return "ERROR: no existe el codigo " + trackingCode;
    }

    switch (action)
    {
    case GuiAction::OUT_FOR_DELIVERY:
        if (package->deliveryMethod != DeliveryMethod::HOME_DELIVERY)
        {
            return "ERROR: es retiro en agencia; usa Entregar";
        }
        if (!app_->updatePackageStatus(trackingCode,
                                       PackageStatus::OUT_FOR_DELIVERY))
        {
            return std::string("ERROR: no se puede pasar a reparto desde ") +
                   statusName(package->status);
        }
        return "OK: " + trackingCode + " en reparto";

    case GuiAction::DELIVER:
        if (!app_->updatePackageStatus(trackingCode, PackageStatus::DELIVERED))
        {
            if (package->paymentType == PaymentType::CASH_ON_DELIVERY &&
                package->paymentStatus != PaymentStatus::PAID)
            {
                return "ERROR: cobro destino sin pagar; marca el pago primero";
            }
            return std::string("ERROR: no se puede entregar desde ") +
                   statusName(package->status);
        }
        return "OK: " + trackingCode + " entregado";

    case GuiAction::RETURN:
        if (!app_->updatePackageStatus(trackingCode, PackageStatus::RETURNED))
        {
            return std::string("ERROR: no se puede devolver desde ") +
                   statusName(package->status);
        }
        return "OK: " + trackingCode + " devuelto";

    case GuiAction::CANCEL:
        if (!app_->cancelPackage(trackingCode))
        {
            return "ERROR: solo se cancela un paquete registrado";
        }
        return "OK: " + trackingCode + " cancelado";

    case GuiAction::MARK_PAID:
        if (!app_->updatePaymentStatus(trackingCode, PaymentStatus::PAID))
        {
            return "ERROR: no se pudo marcar el pago";
        }
        return "OK: " + trackingCode + " marcado como pagado";
    }

    return "ERROR: accion desconocida";
}

std::string GuiModel::dispatch(const std::string& agencyId)
{
    if (agencyId.empty())
    {
        return "ERROR: escribe la agencia que despacha";
    }

    const std::optional<Package> package = app_->dispatchNextPackage(agencyId);
    if (!package.has_value())
    {
        return "ERROR: no hay paquetes despachables en " + agencyId;
    }

    if (package->status == PackageStatus::OUT_FOR_DELIVERY)
    {
        return "OK: " + package->trackingCode + " salio a reparto en " + agencyId;
    }

    return "OK: " + package->trackingCode + " entregado en " + agencyId;
}

std::string GuiModel::track(const std::string& trackingCode) const
{
    const std::optional<Package> package = app_->trackPackage(trackingCode);
    if (!package.has_value())
    {
        return "No existe el codigo " + trackingCode;
    }

    std::ostringstream out;
    out << package->trackingCode << " · " << statusName(package->status) << " · "
        << paymentName(package->paymentStatus) << " · "
        << deliveryName(package->deliveryMethod) << " · destino "
        << package->targetAgencyId << " · " << levelName(package->serviceLevel)
        << " · " << weightText(package->weightKg) << " kg · "
        << money(totalCents(*package));
    return out.str();
}

Designar::DynArray<HistoryRow> GuiModel::history(const std::string& trackingCode) const
{
    Designar::DynArray<HistoryRow> rows;
    const Designar::DynArray<PackageEvent> events =
        app_->packageHistory(trackingCode);

    for (std::size_t i = 0; i < events.size(); ++i)
    {
        HistoryRow row;
        row.when = timestamp(events[i].at);
        row.status = statusName(events[i].status);
        row.agency = events[i].agencyId.empty() ? "-" : events[i].agencyId;
        row.note = events[i].note;
        rows.append(row);
    }

    return rows;
}

// --- Reportes ---------------------------------------------------------------

std::string GuiModel::revenue() const
{
    return money(app_->totalRevenueCents());
}

Designar::DynArray<std::string> GuiModel::statusCounts() const
{
    const PackageStatus statuses[6] = {
        PackageStatus::REGISTERED,        PackageStatus::IN_TRANSIT,
        PackageStatus::AT_LOCAL_AGENCY,   PackageStatus::OUT_FOR_DELIVERY,
        PackageStatus::DELIVERED,         PackageStatus::RETURNED};

    Designar::DynArray<std::string> rows;
    for (const PackageStatus status : statuses)
    {
        const Designar::DynArray<Package> group = app_->packagesByStatus(status);
        rows.append(std::string(statusName(status)) + ": " +
                    std::to_string(group.size()));
    }
    return rows;
}

Designar::DynArray<std::string> GuiModel::agencyTotals() const
{
    const Reports reports(*app_);
    const Designar::DynArray<AgencyTotals> totals = reports.byAgency();

    Designar::DynArray<std::string> rows;
    for (std::size_t i = 0; i < totals.size(); ++i)
    {
        std::ostringstream out;
        out << totals[i].agencyId << " · " << totals[i].packages
            << " paquetes · " << totals[i].delivered << " entregados · "
            << money(totals[i].revenueCents);
        rows.append(out.str());
    }
    return rows;
}

// --- Persistencia -----------------------------------------------------------

bool GuiModel::save() const
{
    return app_->save(kSnapshotPath);
}

bool GuiModel::load()
{
    return app_->load(kSnapshotPath);
}

void GuiModel::resetDemo()
{
    app_ = std::make_unique<NodeDispatch>();
    seed();
}

} // namespace nodedispatch
