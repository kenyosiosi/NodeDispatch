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
#include <limits>
#include <locale>
#include <sstream>
#include <string>

#include "nodedispatch/agency_api.hpp"
#include "nodedispatch/enum_names.hpp"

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

// totalCents suma base y recargo en un int64_t: la base no puede acercarse
// tanto a INT64_MAX que la suma desborde.
bool moneyFits(std::int64_t baseCents, std::int64_t surchargeCents)
{
    return baseCents <= std::numeric_limits<std::int64_t>::max() - surchargeCents;
}

// --- Codec del snapshot ND1 (S4.2) ----------------------------------------

// Escapa saltos de linea, retorno de carro y la barra invertida dentro de
// std::quoted para que load() pueda leer el registro en una sola linea y para
// que el desescape sea reversible.
std::string escapeForSnapshot(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 4);
    for (char c : text)
    {
        if (c == '\\')
        {
            out += "\\\\";
        }
        else if (c == '\n')
        {
            out += "\\n";
        }
        else if (c == '\r')
        {
            out += "\\r";
        }
        else
        {
            out += c;
        }
    }
    return out;
}

std::string quoted(const std::string& text)
{
    std::ostringstream out;
    out << std::quoted(escapeForSnapshot(text));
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

// Deshace el escape de \\, \n y \r que hace escapeForSnapshot al guardar.
std::string unescapeFromSnapshot(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '\\' && i + 1 < text.size())
        {
            char next = text[i + 1];
            if (next == '\\')
            {
                out += '\\';
                ++i;
                continue;
            }
            if (next == 'n')
            {
                out += '\n';
                ++i;
                continue;
            }
            if (next == 'r')
            {
                out += '\r';
                ++i;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

// Helpers para parsear enums desde string (inverso de nameOf).
bool parsePaymentType(const std::string& s, PaymentType& out)
{
    if (s == "PREPAID") { out = PaymentType::PREPAID; return true; }
    if (s == "CASH_ON_DELIVERY") { out = PaymentType::CASH_ON_DELIVERY; return true; }
    return false;
}

bool parsePaymentStatus(const std::string& s, PaymentStatus& out)
{
    if (s == "PENDING") { out = PaymentStatus::PENDING; return true; }
    if (s == "PAID") { out = PaymentStatus::PAID; return true; }
    if (s == "FAILED") { out = PaymentStatus::FAILED; return true; }
    return false;
}

bool parseDeliveryMethod(const std::string& s, DeliveryMethod& out)
{
    if (s == "AGENCY_PICKUP") { out = DeliveryMethod::AGENCY_PICKUP; return true; }
    if (s == "HOME_DELIVERY") { out = DeliveryMethod::HOME_DELIVERY; return true; }
    return false;
}

bool parseServiceLevel(const std::string& s, ServiceLevel& out)
{
    if (s == "EXPRESS_24H") { out = ServiceLevel::EXPRESS_24H; return true; }
    if (s == "PRIORITY") { out = ServiceLevel::PRIORITY; return true; }
    if (s == "STANDARD") { out = ServiceLevel::STANDARD; return true; }
    return false;
}

bool parsePackageStatus(const std::string& s, PackageStatus& out)
{
    if (s == "REGISTERED") { out = PackageStatus::REGISTERED; return true; }
    if (s == "IN_TRANSIT") { out = PackageStatus::IN_TRANSIT; return true; }
    if (s == "AT_LOCAL_AGENCY") { out = PackageStatus::AT_LOCAL_AGENCY; return true; }
    if (s == "OUT_FOR_DELIVERY") { out = PackageStatus::OUT_FOR_DELIVERY; return true; }
    if (s == "DELIVERED") { out = PackageStatus::DELIVERED; return true; }
    if (s == "RETURNED") { out = PackageStatus::RETURNED; return true; }
    return false;
}

bool parseReturnReason(const std::string& s, ReturnReason& out)
{
    if (s == "NONE") { out = ReturnReason::NONE; return true; }
    if (s == "PAYMENT_FAILED") { out = ReturnReason::PAYMENT_FAILED; return true; }
    if (s == "RECIPIENT_ABSENT") { out = ReturnReason::RECIPIENT_ABSENT; return true; }
    if (s == "CANCELLED") { out = ReturnReason::CANCELLED; return true; }
    return false;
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

    // Rechaza NaN, infinito y peso no positivo.
    if (!(package.weightKg > 0.0))
    {
        return false;
    }

    // Rechaza estados finales que solo se alcanzan por transiciones validadas.
    if (package.status == PackageStatus::DELIVERED ||
        package.status == PackageStatus::OUT_FOR_DELIVERY ||
        package.status == PackageStatus::RETURNED)
    {
        return false;
    }

    if (package.baseCents < 0 || package.deliverySurchargeCents < 0)
    {
        return false;
    }

    // totalCents suma base y recargo: una base pegada a INT64_MAX desborda.
    if (!moneyFits(package.baseCents, package.deliverySurchargeCents))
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
    const std::optional<Package> oldPackage = packages_.find(trackingCode);
    if (!oldPackage.has_value())
    {
        return false;
    }
    const PaymentStatus oldStatus = oldPackage->paymentStatus;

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

    // Solo reencola si hubo un cambio real PENDING -> PAID y el paquete
    // esta en la agencia. Evita entradas duplicadas en la cola por pagos
    // repetidos (no-op).
    if (oldStatus == PaymentStatus::PENDING &&
        status == PaymentStatus::PAID &&
        package->status == PackageStatus::AT_LOCAL_AGENCY)
    {
        queues_.enqueue(makeEntry(*package));
    }

    logEvent(audit_, trackingCode, package->status, "",
             std::string("Pago: ") + nameOf(status));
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
        << '|' << nameOf(package.paymentType)
        << '|' << nameOf(package.paymentStatus)
        << '|' << nameOf(package.deliveryMethod)
        << '|' << nameOf(package.serviceLevel)
        << '|' << nameOf(package.status)
        << '|' << nameOf(package.returnReason)
        << '|' << package.createdAt << '|' << package.updatedAt << '\n';
}

void writeEvent(std::ostream& out, const PackageEvent& event)
{
    out << "EVENT|" << quoted(event.trackingCode) << '|'
        << nameOf(event.status) << '|'
        << event.at << '|' << quoted(event.agencyId) << '|' << quoted(event.note)
        << '\n';
}

} // namespace

bool NodeDispatch::save(const std::string& path) const
{
    const std::string tmpPath = path + ".tmp";
    std::ofstream out(tmpPath, std::ios::binary);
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
    if (!out.good())
    {
        std::remove(tmpPath.c_str());
        return false;
    }

    out.close();
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0)
    {
        std::remove(tmpPath.c_str());
        return false;
    }

    return true;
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
            agency.id = unescapeFromSnapshot(fields[1]);
            agency.name = unescapeFromSnapshot(fields[2]);
            agency.location.state = unescapeFromSnapshot(fields[3]);
            agency.location.city = unescapeFromSnapshot(fields[4]);
            agency.location.exactAddress = unescapeFromSnapshot(fields[5]);
            agency.location.postalCode = unescapeFromSnapshot(fields[6]);

            const std::string parentId = unescapeFromSnapshot(fields[7]);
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
            client.nationalId = unescapeFromSnapshot(fields[1]);
            client.firstName = unescapeFromSnapshot(fields[2]);
            client.lastName = unescapeFromSnapshot(fields[3]);
            client.phone = unescapeFromSnapshot(fields[4]);
            client.address.state = unescapeFromSnapshot(fields[5]);
            client.address.city = unescapeFromSnapshot(fields[6]);
            client.address.exactAddress = unescapeFromSnapshot(fields[7]);
            client.address.postalCode = unescapeFromSnapshot(fields[8]);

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
            package.trackingCode = unescapeFromSnapshot(fields[1]);
            package.senderId = unescapeFromSnapshot(fields[2]);
            package.receiverId = unescapeFromSnapshot(fields[3]);
            package.targetAgencyId = unescapeFromSnapshot(fields[4]);

            PaymentType paymentType;
            PaymentStatus paymentStatus;
            DeliveryMethod deliveryMethod;
            ServiceLevel serviceLevel;
            PackageStatus status;
            ReturnReason returnReason;

            if (package.trackingCode.empty() ||
                packageIds.insert(package.trackingCode, 0) == nullptr ||
                clientIds.search(package.senderId) == nullptr ||
                clientIds.search(package.receiverId) == nullptr ||
                agencyIds.search(package.targetAgencyId) == nullptr ||
                fields[5].empty() ||
                !parseInt64(fields[6], package.baseCents) ||
                !parseInt64(fields[7], package.deliverySurchargeCents) ||
                !parsePaymentType(fields[8], paymentType) ||
                !parsePaymentStatus(fields[9], paymentStatus) ||
                !parseDeliveryMethod(fields[10], deliveryMethod) ||
                !parseServiceLevel(fields[11], serviceLevel) ||
                !parsePackageStatus(fields[12], status) ||
                !parseReturnReason(fields[13], returnReason) ||
                !parseInt64(fields[14], package.createdAt) ||
                !parseInt64(fields[15], package.updatedAt) ||
                package.baseCents < 0 || package.deliverySurchargeCents < 0 ||
                !moneyFits(package.baseCents, package.deliverySurchargeCents))
            {
                return false;
            }

            {
                std::istringstream weightStream(fields[5]);
                weightStream.imbue(std::locale::classic());
                weightStream >> package.weightKg;
                if (weightStream.fail() || weightStream.peek() != std::char_traits<char>::eof() ||
                    !(package.weightKg > 0.0))
                {
                    return false;
                }
            }

            package.paymentType = paymentType;
            package.paymentStatus = paymentStatus;
            package.deliveryMethod = deliveryMethod;
            package.serviceLevel = serviceLevel;
            package.status = status;
            package.returnReason = returnReason;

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
            PackageStatus status;

            const bool hasAgency = fields.size() == 6;
            event.trackingCode = unescapeFromSnapshot(fields[1]);
            event.agencyId = hasAgency ? unescapeFromSnapshot(fields[4]) : std::string();
            event.note = hasAgency ? unescapeFromSnapshot(fields[5])
                                   : unescapeFromSnapshot(fields[4]);

            if (packageIds.search(event.trackingCode) == nullptr ||
                !parsePackageStatus(fields[2], status) ||
                !parseInt64(fields[3], event.at))
            {
                return false;
            }

            event.status = status;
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
