// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion de la fachada (N3)
//
// La fachada orquesta los modulos; no reimplementa sus reglas. Cada validacion
// que ya vive en un modulo se delega, para que la tabla de transiciones o la
// normalizacion del pago existan una sola vez.
// -----------------------------------------------------------------------------

#include "nodedispatch/node_dispatch.hpp"

#include <algorithm>
#include <cstddef>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

#include "nodedispatch/agency_api.hpp"

namespace nodedispatch {

namespace {

std::int64_t nowSeconds()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

// Un caracter de control dentro de un campo parte el registro ND1 en dos lineas
// y load() deja de releer el archivo. Se rechaza en la entrada.
bool hasControlChars(const std::string& text)
{
    for (const char ch : text)
    {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F)
        {
            return true;
        }
    }
    return false;
}

bool addressHasControlChars(const Address& address)
{
    return hasControlChars(address.state) || hasControlChars(address.city) ||
           hasControlChars(address.exactAddress) || hasControlChars(address.postalCode);
}

bool clientHasControlChars(const Client& client)
{
    return hasControlChars(client.nationalId) || hasControlChars(client.firstName) ||
           hasControlChars(client.lastName) || hasControlChars(client.phone) ||
           addressHasControlChars(client.address);
}

bool agencyHasControlChars(const Agency& agency)
{
    return hasControlChars(agency.id) || hasControlChars(agency.name) ||
           hasControlChars(agency.parentId) || addressHasControlChars(agency.location);
}

DispatchEntry makeEntry(const Package& package)
{
    DispatchEntry entry;
    entry.trackingCode = package.trackingCode;
    entry.agencyId = package.targetAgencyId;
    entry.level = package.serviceLevel;
    entry.createdAt = package.createdAt;
    return entry;
}

void logEvent(AuditLog& log, const std::string& trackingCode, PackageStatus status,
              const std::string& agencyId, const std::string& note)
{
    PackageEvent event;
    event.trackingCode = trackingCode;
    event.status = status;
    event.at = nowSeconds();
    event.agencyId = agencyId;
    event.note = note;
    log.append(event);
}

const char* paymentStatusName(PaymentStatus status)
{
    switch (status)
    {
    case PaymentStatus::PENDING:
        return "PENDING";
    case PaymentStatus::PAID:
        return "PAID";
    case PaymentStatus::FAILED:
        return "FAILED";
    }
    return "DESCONOCIDO";
}

// --- Codec del snapshot ND1 (S4.2) ----------------------------------------

struct NameValue
{
    int value;
    const char* name;
};

const NameValue kPaymentType[] = {{0, "PREPAID"}, {1, "CASH_ON_DELIVERY"}};
const NameValue kPaymentStatus[] = {
    {0, "PENDING"}, {1, "PAID"}, {2, "FAILED"}};
const NameValue kDeliveryMethod[] = {{0, "AGENCY_PICKUP"}, {1, "HOME_DELIVERY"}};
const NameValue kServiceLevel[] = {
    {1, "EXPRESS_24H"}, {2, "PRIORITY"}, {3, "STANDARD"}};
const NameValue kPackageStatus[] = {{0, "REGISTERED"}, {1, "IN_TRANSIT"},
                                    {2, "AT_LOCAL_AGENCY"}, {3, "OUT_FOR_DELIVERY"},
                                    {4, "DELIVERED"}, {5, "RETURNED"}};
const NameValue kReturnReason[] = {{0, "NONE"}, {1, "PAYMENT_FAILED"},
                                   {2, "RECIPIENT_ABSENT"}, {3, "CANCELLED"}};

template <std::size_t N>
const char* lookupName(const NameValue (&table)[N], int value)
{
    for (std::size_t i = 0; i < N; ++i)
    {
        if (table[i].value == value)
        {
            return table[i].name;
        }
    }
    return nullptr;
}

template <std::size_t N>
bool lookupValue(const NameValue (&table)[N], const std::string& name, int& out)
{
    for (std::size_t i = 0; i < N; ++i)
    {
        if (name == table[i].name)
        {
            out = table[i].value;
            return true;
        }
    }
    return false;
}

std::string quoted(const std::string& text)
{
    std::ostringstream out;
    out << std::quoted(text);
    return out.str();
}

// Trocea por '|' respetando comillas y los escapes de std::quoted.
bool splitFields(const std::string& line, Designar::DynArray<std::string>& fields)
{
    std::string current;
    bool inQuotes = false;
    bool escaped = false;

    for (const char c : line)
    {
        if (escaped)
        {
            current += c;
            escaped = false;
            continue;
        }
        if (inQuotes && c == '\\')
        {
            escaped = true;
            continue;
        }
        if (c == '"')
        {
            inQuotes = !inQuotes;
            continue;
        }
        if (c == '|' && !inQuotes)
        {
            fields.append(current);
            current.clear();
            continue;
        }
        current += c;
    }

    if (inQuotes || escaped)
    {
        return false;
    }

    fields.append(current);
    return true;
}

bool parseInt64(const std::string& text, std::int64_t& out)
{
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    in >> out;
    return !in.fail() && in.peek() == std::char_traits<char>::eof();
}

} // namespace

// --- Jerarquia ---------------------------------------------------------------
// La traduccion al contrato publico vive en AgencyApi (S3.7), no aqui.

bool NodeDispatch::addAgency(const Agency& agency, const std::string& parentId)
{
    if (agencyHasControlChars(agency) || hasControlChars(parentId))
    {
        return false;
    }

    AgencyApi api(agencies_);
    return api.addAgency(agency, parentId);
}

std::optional<Agency> NodeDispatch::findAgency(const std::string& id) const
{
    const AgencyApi api(agencies_);
    return api.findAgency(id);
}

Designar::DynArray<Agency> NodeDispatch::listDescendants(const std::string& id) const
{
    const AgencyApi api(agencies_);
    return api.listDescendants(id);
}

Designar::DynArray<Agency> NodeDispatch::listAgencies() const
{
    const AgencyApi api(agencies_);
    return api.listAgencies();
}

bool NodeDispatch::renameAgency(const std::string& id, const std::string& name,
                                const Address& location)
{
    if (hasControlChars(id) || hasControlChars(name) ||
        addressHasControlChars(location))
    {
        return false;
    }

    AgencyApi api(agencies_);
    return api.renameAgency(id, name, location);
}

// --- Clientes ----------------------------------------------------------------

bool NodeDispatch::registerClient(const Client& client)
{
    if (clientHasControlChars(client))
    {
        return false;
    }

    return clients_.add(client) == OperationResult::OK;
}

std::optional<Client> NodeDispatch::findClient(const std::string& nationalId) const
{
    return clients_.find(nationalId);
}

Designar::DynArray<Client> NodeDispatch::listClients() const
{
    return clients_.all();
}

bool NodeDispatch::updateClient(const Client& client)
{
    if (clientHasControlChars(client))
    {
        return false;
    }

    return clients_.update(client) == OperationResult::OK;
}

// --- Paquetes ----------------------------------------------------------------

bool NodeDispatch::registerPackage(const Package& pkg)
{
    Package package = pkg;

    if (hasControlChars(package.trackingCode) || hasControlChars(package.senderId) ||
        hasControlChars(package.receiverId) ||
        hasControlChars(package.targetAgencyId))
    {
        return false;
    }

    if (package.weightKg <= 0.0)
    {
        return false;
    }

    if (package.baseCents < 0 || package.deliverySurchargeCents < 0)
    {
        return false;
    }

    if (package.senderId.empty() || package.receiverId.empty() ||
        package.targetAgencyId.empty())
    {
        return false;
    }

    if (!clients_.contains(package.senderId) ||
        !clients_.contains(package.receiverId))
    {
        return false;
    }

    if (!agencies_.findAgency(package.targetAgencyId).has_value())
    {
        return false;
    }

    // Codigo vacio: se genera uno con el formato ND-AAAAMMDD-NNNNNN (N2). Tras
    // load() el generador no conoce los codigos ya usados, asi que se saltan
    // los que existan en el engine.
    if (package.trackingCode.empty())
    {
        do
        {
            if (codes_.next(nowSeconds(), package.trackingCode) != OperationResult::OK)
            {
                return false;
            }
        } while (packages_.contains(package.trackingCode));
    }

    // Regla del SDD 5.2: el tipo de pago fija el estado inicial del cobro.
    package.paymentStatus = package.paymentType == PaymentType::PREPAID
                                ? PaymentStatus::PAID
                                : PaymentStatus::PENDING;

    if (package.createdAt == 0)
    {
        package.createdAt = nowSeconds();
    }
    package.updatedAt = package.createdAt;

    if (packages_.add(package) != OperationResult::OK)
    {
        return false; // codigo duplicado
    }

    // Un paquete puede registrarse ya en la agencia destino (previo traslado
    // manual): entonces entra en el inventario y en la cola de despacho.
    if (package.status == PackageStatus::AT_LOCAL_AGENCY)
    {
        inventory_.add(package.targetAgencyId, package.trackingCode);
        queues_.enqueue(makeEntry(package));
    }

    logEvent(audit_, package.trackingCode, package.status, "", "Alta en el sistema");
    return true;
}

std::optional<Package> NodeDispatch::trackPackage(const std::string& trackingCode) const
{
    return packages_.find(trackingCode);
}

bool NodeDispatch::updatePaymentStatus(const std::string& trackingCode,
                                       PaymentStatus status)
{
    if (packages_.updatePaymentStatus(trackingCode, status, nowSeconds()) !=
        OperationResult::OK)
    {
        return false;
    }

    const std::optional<Package> package = packages_.find(trackingCode);
    if (!package.has_value())
    {
        return false;
    }

    // Si la cola ya lo habia descartado por impago, vuelve a entrar al cobrarse.
    // Si aun conserva su entrada, la eliminacion perezosa descarta la copia.
    if (status == PaymentStatus::PAID &&
        package->status == PackageStatus::AT_LOCAL_AGENCY)
    {
        queues_.enqueue(makeEntry(*package));
    }

    logEvent(audit_, trackingCode, package->status, "",
             std::string("Pago: ") + paymentStatusName(status));
    return true;
}

bool NodeDispatch::updatePackageStatus(const std::string& trackingCode,
                                       PackageStatus status)
{
    if (packages_.updateStatus(trackingCode, status, nowSeconds()) !=
        OperationResult::OK)
    {
        return false;
    }

    const std::optional<Package> package = packages_.find(trackingCode);
    if (!package.has_value())
    {
        return false;
    }

    // Inventario y cola siguen al estado; el paquete sigue siendo del engine.
    if (status == PackageStatus::AT_LOCAL_AGENCY)
    {
        inventory_.add(package->targetAgencyId, trackingCode);
        queues_.enqueue(makeEntry(*package));
    }
    else if (status != PackageStatus::IN_TRANSIT && status != PackageStatus::REGISTERED)
    {
        inventory_.remove(package->targetAgencyId, trackingCode);
    }

    logEvent(audit_, trackingCode, status, "", "Cambio de estado");
    return true;
}

bool NodeDispatch::cancelPackage(const std::string& trackingCode)
{
    // La tabla 5.1 solo permite salir de REGISTERED; el engine lo valida.
    return updatePackageStatus(trackingCode, PackageStatus::RETURNED);
}

bool NodeDispatch::scanPackage(const std::string& trackingCode,
                               const std::string& agencyId)
{
    if (trackingCode.empty() || agencyId.empty() ||
        !agencies_.contains(agencyId))
    {
        return false;
    }

    const std::optional<Package> package = packages_.find(trackingCode);
    if (!package.has_value())
    {
        return false;
    }

    // Salida de la sede de origen: el primer escaneo pone el paquete en ruta.
    if (package->status == PackageStatus::REGISTERED)
    {
        if (packages_.updateStatus(trackingCode, PackageStatus::IN_TRANSIT,
                                   nowSeconds()) != OperationResult::OK)
        {
            return false;
        }

        logEvent(audit_, trackingCode, PackageStatus::IN_TRANSIT, agencyId,
                 "Salio de la sede");
        return true;
    }

    if (package->status != PackageStatus::IN_TRANSIT)
    {
        return false;
    }

    // En ruta: el escaneo en la agencia destino lo deja disponible; en
    // cualquier otra sede solo se anota el paso, sin cambiar de estado.
    if (agencyId != package->targetAgencyId)
    {
        logEvent(audit_, trackingCode, PackageStatus::IN_TRANSIT, agencyId,
                 "Paso por la sede");
        return true;
    }

    if (packages_.updateStatus(trackingCode, PackageStatus::AT_LOCAL_AGENCY,
                               nowSeconds()) != OperationResult::OK)
    {
        return false;
    }

    const std::optional<Package> arrived = packages_.find(trackingCode);
    if (!arrived.has_value())
    {
        return false;
    }

    inventory_.add(arrived->targetAgencyId, trackingCode);
    queues_.enqueue(makeEntry(*arrived));

    logEvent(audit_, trackingCode, PackageStatus::AT_LOCAL_AGENCY, agencyId,
             "Llego a la sede");
    return true;
}

Designar::DynArray<PackageEvent> NodeDispatch::packageHistory(
    const std::string& trackingCode) const
{
    return audit_.history(trackingCode);
}

// --- Despacho ----------------------------------------------------------------

std::optional<Package> NodeDispatch::dispatchNextPackage(const std::string& agencyId)
{
    if (agencyId.empty())
    {
        return std::nullopt;
    }

    // Los paquetes que no se pueden despachar (por ejemplo, Cobro Destino sin
    // pagar) se descartan de la cola: al cobrarse vuelven a entrar. Asi una
    // mora grande no se recorre en cada despacho.
    const std::size_t attempts = queues_.size(agencyId);

    std::optional<Package> dispatched;

    for (std::size_t i = 0; i < attempts; ++i)
    {
        const std::optional<DispatchEntry> entry = queues_.dispatch(agencyId, packages_);
        if (!entry.has_value())
        {
            break;
        }

        const std::optional<Package> package = packages_.find(entry->trackingCode);
        if (!package.has_value())
        {
            continue; // el engine ya no lo tiene: la entrada se descarta
        }

        const PackageStatus next =
            package->deliveryMethod == DeliveryMethod::HOME_DELIVERY
                ? PackageStatus::OUT_FOR_DELIVERY
                : PackageStatus::DELIVERED;

        if (packages_.updateStatus(entry->trackingCode, next, nowSeconds()) !=
            OperationResult::OK)
        {
            continue; // impago: updatePaymentStatus lo reencola al cobrarse
        }

        inventory_.remove(agencyId, entry->trackingCode);
        logEvent(audit_, entry->trackingCode, next, agencyId,
                 next == PackageStatus::OUT_FOR_DELIVERY ? "Despacho a reparto"
                                                         : "Entregado en agencia");

        dispatched = packages_.find(entry->trackingCode);
        break;
    }

    return dispatched;
}

// --- Consultas ---------------------------------------------------------------

Designar::DynArray<Package> NodeDispatch::packagesAtAgency(
    const std::string& agencyId) const
{
    Designar::DynArray<Package> out;

    // El inventario guarda los codigos que estan fisicamente en la agencia.
    const Designar::DynArray<std::string> codes = inventory_.listSorted(agencyId);
    for (std::size_t i = 0; i < codes.size(); ++i)
    {
        const std::optional<Package> package = packages_.find(codes[i]);
        if (package.has_value())
        {
            out.append(*package);
        }
    }

    return out;
}

Designar::DynArray<Package> NodeDispatch::packagesByStatus(PackageStatus status) const
{
    return packages_.byStatus(status);
}

std::int64_t NodeDispatch::totalRevenueCents() const
{
    std::int64_t total = 0;

    const Designar::DynArray<Package> all = packages_.all();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const Package& package = all[i];
        if (package.paymentStatus != PaymentStatus::PAID)
        {
            continue; // solo se cobra lo efectivamente pagado
        }

        total += totalCents(package);
    }

    return total;
}

// --- Persistencia (S4.2) -----------------------------------------------------

namespace {

void writeAgency(std::ostream& out, const Agency& agency)
{
    out << "AGENCY|" << quoted(agency.id) << '|' << quoted(agency.name) << '|'
        << quoted(agency.location.state) << '|' << quoted(agency.location.city) << '|'
        << quoted(agency.location.exactAddress) << '|'
        << quoted(agency.location.postalCode) << '|' << quoted(agency.parentId) << '\n';
}

void writeClient(std::ostream& out, const Client& client)
{
    out << "CLIENT|" << quoted(client.nationalId) << '|' << quoted(client.firstName) << '|'
        << quoted(client.lastName) << '|' << quoted(client.phone) << '|'
        << quoted(client.address.state) << '|' << quoted(client.address.city) << '|'
        << quoted(client.address.exactAddress) << '|' << quoted(client.address.postalCode)
        << '\n';
}

void writePackage(std::ostream& out, const Package& package)
{
    out << "PACKAGE|" << quoted(package.trackingCode) << '|' << quoted(package.senderId)
        << '|' << quoted(package.receiverId) << '|' << quoted(package.targetAgencyId) << '|';

    std::ostringstream weight;
    weight.imbue(std::locale::classic());
    weight << std::setprecision(std::numeric_limits<double>::max_digits10) << package.weightKg;

    out << weight.str() << '|' << package.baseCents << '|' << package.deliverySurchargeCents
        << '|' << lookupName(kPaymentType, static_cast<int>(package.paymentType))
        << '|' << lookupName(kPaymentStatus, static_cast<int>(package.paymentStatus))
        << '|' << lookupName(kDeliveryMethod, static_cast<int>(package.deliveryMethod))
        << '|' << lookupName(kServiceLevel, static_cast<int>(package.serviceLevel))
        << '|' << lookupName(kPackageStatus, static_cast<int>(package.status))
        << '|' << lookupName(kReturnReason, static_cast<int>(package.returnReason))
        << '|' << package.createdAt << '|' << package.updatedAt << '\n';
}

void writeEvent(std::ostream& out, const PackageEvent& event)
{
    out << "EVENT|" << quoted(event.trackingCode) << '|'
        << lookupName(kPackageStatus, static_cast<int>(event.status)) << '|'
        << event.at << '|' << quoted(event.agencyId) << '|' << quoted(event.note)
        << '\n';
}

} // namespace

bool NodeDispatch::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary);
    if (!out)
    {
        return false;
    }

    out << "ND1\n";

    // Agencias: raiz primero y luego por niveles, para que cada padre exista
    // antes que sus hijos al cargar.
    const std::optional<Agency> root = agencies_.root();
    if (root.has_value())
    {
        writeAgency(out, *root);

        const Designar::DynArray<Agency> rest = agencies_.levelOrder(root->id);
        for (std::size_t i = 0; i < rest.size(); ++i)
        {
            if (rest[i].id != root->id)
            {
                writeAgency(out, rest[i]);
            }
        }
    }

    Designar::DynArray<Client> clients = clients_.all();
    std::sort(clients.begin(), clients.end(), [](const Client& a, const Client& b) {
        return a.nationalId < b.nationalId;
    });
    for (std::size_t i = 0; i < clients.size(); ++i)
    {
        writeClient(out, clients[i]);
    }

    Designar::DynArray<Package> packages = packages_.all();
    std::sort(packages.begin(), packages.end(), [](const Package& a, const Package& b) {
        return a.trackingCode < b.trackingCode;
    });
    for (std::size_t i = 0; i < packages.size(); ++i)
    {
        writePackage(out, packages[i]);
    }

    const Designar::DynArray<PackageEvent> events = audit_.all();
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        writeEvent(out, events[i]);
    }

    out.flush();
    return out.good();
}

bool NodeDispatch::load(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
    {
        return false;
    }

    std::string line;
    if (!std::getline(in, line))
    {
        return false;
    }
    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }
    if (line != "ND1")
    {
        return false; // version desconocida: no se adivina
    }

    // Todo se valida antes de tocar el estado.
    Designar::DynArray<Agency> agencyData;
    Designar::DynArray<std::string> agencyParents;
    Designar::DynArray<Client> clientData;
    Designar::DynArray<Package> packageData;
    Designar::DynArray<PackageEvent> eventData;

    Designar::HashMap<std::string, int> agencyIds;
    std::size_t rootCount = 0;
    Designar::HashMap<std::string, int> clientIds;
    Designar::HashMap<std::string, int> packageIds;

    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (line.empty())
        {
            continue;
        }

        Designar::DynArray<std::string> fields;
        if (!splitFields(line, fields) || fields.size() < 2)
        {
            return false;
        }

        const std::string& tag = fields[0];

        if (tag == "AGENCY")
        {
            if (fields.size() != 8)
            {
                return false;
            }

            Agency agency;
            agency.id = fields[1];
            agency.name = fields[2];
            agency.location.state = fields[3];
            agency.location.city = fields[4];
            agency.location.exactAddress = fields[5];
            agency.location.postalCode = fields[6];

            const std::string parentId = fields[7];
            if (agency.id.empty() ||
                agencyIds.insert(agency.id, 0) == nullptr)
            {
                return false;
            }
            if (!parentId.empty() && agencyIds.search(parentId) == nullptr)
            {
                return false; // padre debe aparecer antes
            }

            if (parentId.empty())
            {
                ++rootCount;
            }

            agencyData.append(agency);
            agencyParents.append(parentId);
        }
        else if (tag == "CLIENT")
        {
            if (fields.size() != 9)
            {
                return false;
            }

            Client client;
            client.nationalId = fields[1];
            client.firstName = fields[2];
            client.lastName = fields[3];
            client.phone = fields[4];
            client.address.state = fields[5];
            client.address.city = fields[6];
            client.address.exactAddress = fields[7];
            client.address.postalCode = fields[8];

            if (client.nationalId.empty() || clientIds.insert(client.nationalId, 0) == nullptr)
            {
                return false;
            }
            clientData.append(client);
        }
        else if (tag == "PACKAGE")
        {
            if (fields.size() != 16)
            {
                return false;
            }

            Package package;
            package.trackingCode = fields[1];
            package.senderId = fields[2];
            package.receiverId = fields[3];
            package.targetAgencyId = fields[4];

            int paymentTypeValue = 0;
            int paymentStatusValue = 0;
            int deliveryMethodValue = 0;
            int serviceLevelValue = 0;
            int statusValue = 0;
            int returnReasonValue = 0;

            if (package.trackingCode.empty() ||
                packageIds.insert(package.trackingCode, 0) == nullptr ||
                clientIds.search(package.senderId) == nullptr ||
                clientIds.search(package.receiverId) == nullptr ||
                agencyIds.search(package.targetAgencyId) == nullptr ||
                fields[5].empty() ||
                !parseInt64(fields[6], package.baseCents) ||
                !parseInt64(fields[7], package.deliverySurchargeCents) ||
                !lookupValue(kPaymentType, fields[8], paymentTypeValue) ||
                !lookupValue(kPaymentStatus, fields[9], paymentStatusValue) ||
                !lookupValue(kDeliveryMethod, fields[10], deliveryMethodValue) ||
                !lookupValue(kServiceLevel, fields[11], serviceLevelValue) ||
                !lookupValue(kPackageStatus, fields[12], statusValue) ||
                !lookupValue(kReturnReason, fields[13], returnReasonValue) ||
                !parseInt64(fields[14], package.createdAt) ||
                !parseInt64(fields[15], package.updatedAt) ||
                package.baseCents < 0 || package.deliverySurchargeCents < 0)
            {
                return false;
            }

            {
                std::istringstream weightStream(fields[5]);
                weightStream.imbue(std::locale::classic());
                weightStream >> package.weightKg;
                if (weightStream.fail() || weightStream.peek() != std::char_traits<char>::eof() ||
                    package.weightKg <= 0.0)
                {
                    return false;
                }
            }

            package.paymentType = static_cast<PaymentType>(paymentTypeValue);
            package.paymentStatus = static_cast<PaymentStatus>(paymentStatusValue);
            package.deliveryMethod = static_cast<DeliveryMethod>(deliveryMethodValue);
            package.serviceLevel = static_cast<ServiceLevel>(serviceLevelValue);
            package.status = static_cast<PackageStatus>(statusValue);
            package.returnReason = static_cast<ReturnReason>(returnReasonValue);

            // La regla COD del SDD 5.2 tambien muerde al cargar: un archivo
            // editado a mano no puede publicar una entrega impaga.
            if (package.status == PackageStatus::DELIVERED &&
                package.paymentStatus != PaymentStatus::PAID)
            {
                return false;
            }

            packageData.append(package);
        }
        else if (tag == "EVENT")
        {
            // 5 campos es el formato anterior (sin sede); se acepta para no
            // invalidar snapshots ya guardados.
            if (fields.size() != 5 && fields.size() != 6)
            {
                return false;
            }

            PackageEvent event;
            int statusValue = 0;

            const bool hasAgency = fields.size() == 6;
            event.trackingCode = fields[1];
            event.agencyId = hasAgency ? fields[4] : std::string();
            event.note = hasAgency ? fields[5] : fields[4];

            if (packageIds.search(event.trackingCode) == nullptr ||
                !lookupValue(kPackageStatus, fields[2], statusValue) ||
                !parseInt64(fields[3], event.at))
            {
                return false;
            }

            event.status = static_cast<PackageStatus>(statusValue);
            eventData.append(event);
        }
        else
        {
            return false; // etiqueta desconocida
        }
    }

    // Un arbol tiene una sola raiz. Sin esta comprobacion, la segunda agencia
    // raiz hacia fallar addAgency a mitad de la aplicacion y el estado quedaba
    // a medias, que es justo lo que load() promete no hacer (issue #42).
    if (agencyData.size() > 0 && rootCount != 1)
    {
        return false;
    }

    // Validado todo, se aplica: el estado anterior se descarta.
    agencies_.clear();
    clients_.clear();
    packages_.clear();
    audit_.clear();
    inventory_.clear();
    queues_.clear();

    for (std::size_t i = 0; i < agencyData.size(); ++i)
    {
        if (agencies_.addAgency(agencyData[i], agencyParents[i]) != OperationResult::OK)
        {
            return false;
        }
    }

    for (std::size_t i = 0; i < clientData.size(); ++i)
    {
        if (clients_.add(clientData[i]) != OperationResult::OK)
        {
            return false;
        }
    }

    for (std::size_t i = 0; i < packageData.size(); ++i)
    {
        if (packages_.add(packageData[i]) != OperationResult::OK)
        {
            return false;
        }

        // Inventario y cola se reconstruyen desde el estado fisico (S3.1).
        if (packageData[i].status == PackageStatus::AT_LOCAL_AGENCY)
        {
            inventory_.add(packageData[i].targetAgencyId, packageData[i].trackingCode);
            queues_.enqueue(makeEntry(packageData[i]));
        }
    }

    for (std::size_t i = 0; i < eventData.size(); ++i)
    {
        audit_.append(eventData[i]);
    }

    return true;
}

} // namespace nodedispatch
