// -----------------------------------------------------------------------------
// NodeDispatch - Snapshot ND1: save, load y round-trip (S4.2)
//
// El estado de referencia son 3 agencias, 5 clientes y 10 paquetes, como pide
// la tarjeta. El round-trip se comprueba de la forma mas dura: guardar, cargar
// en una instancia nueva y volver a guardar; los dos archivos deben ser
// identicos byte a byte.
// -----------------------------------------------------------------------------

#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

#include <doctest/doctest.h>

#include "nodedispatch/node_dispatch.hpp"

using namespace nodedispatch;

namespace {

const char* kFileA = "nodedispatch_snapshot_a.nd1";
const char* kFileB = "nodedispatch_snapshot_b.nd1";
const char* kFileBad = "nodedispatch_snapshot_bad.nd1";

Client cliente(const std::string& id, const std::string& nombre)
{
    Client client;
    client.nationalId = id;
    client.firstName = nombre;
    client.lastName = "Perez";
    client.phone = "+58-412-0000000";
    client.address.state = "Distrito Capital";
    client.address.city = "Caracas";
    client.address.exactAddress = "Calle 1";
    client.address.postalCode = "1010";
    return client;
}

Agency agencia(const std::string& id, const std::string& nombre)
{
    Agency agency;
    agency.id = id;
    agency.name = nombre;
    agency.location.state = "Distrito Capital";
    agency.location.city = "Caracas";
    agency.location.exactAddress = "Av. 1";
    agency.location.postalCode = "1010";
    return agency;
}

Package paquete(const std::string& code, const std::string& agency,
                PackageStatus status, std::int64_t createdAt)
{
    Package package;
    package.trackingCode = code;
    package.senderId = "V-1";
    package.receiverId = "V-2";
    package.targetAgencyId = agency;
    package.weightKg = 1.5;
    package.baseCents = 1000;
    package.deliverySurchargeCents = 200;
    package.paymentType = PaymentType::PREPAID;
    package.deliveryMethod = DeliveryMethod::AGENCY_PICKUP;
    package.serviceLevel = ServiceLevel::STANDARD;
    package.status = status;
    package.createdAt = createdAt;
    package.updatedAt = createdAt;
    return package;
}

// 3 agencias, 5 clientes y 10 paquetes en estados distintos.
void buildState(NodeDispatch& app)
{
    app.addAgency(agencia("AG-CCS", "Caracas"), "");
    app.addAgency(agencia("AG-CCS-CH", "Chacao"), "AG-CCS");
    app.addAgency(agencia("AG-VAL", "Valencia"), "AG-CCS");

    for (int i = 1; i <= 5; ++i)
    {
        app.registerClient(cliente("V-" + std::to_string(i), "Cliente " + std::to_string(i)));
    }

    const char* agencias[] = {"AG-CCS", "AG-CCS-CH", "AG-VAL"};

    for (int i = 1; i <= 10; ++i)
    {
        const std::string code = "ND-00000" + std::to_string(i);
        Package p = paquete(code, agencias[i % 3],
                            i % 3 == 0 ? PackageStatus::AT_LOCAL_AGENCY
                                       : PackageStatus::REGISTERED,
                            1795000000 + i);
        REQUIRE(app.registerPackage(p));
    }
}

std::string readFile(const char* path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void removeFile(const char* path)
{
    std::remove(path);
}

} // namespace

TEST_SUITE("dominio/snapshot") {

TEST_CASE("round-trip: guardar, cargar en otra instancia y volver a guardar (S4.2)")
{
    NodeDispatch original;
    buildState(original);

    REQUIRE(original.save(kFileA));

    NodeDispatch cargado;
    REQUIRE(cargado.load(kFileA));

    // Mismo estado visible.
    CHECK(cargado.packagesByStatus(PackageStatus::REGISTERED).size() ==
          original.packagesByStatus(PackageStatus::REGISTERED).size());
    CHECK(cargado.packagesByStatus(PackageStatus::AT_LOCAL_AGENCY).size() ==
          original.packagesByStatus(PackageStatus::AT_LOCAL_AGENCY).size());
    CHECK(cargado.totalRevenueCents() == original.totalRevenueCents());
    CHECK(cargado.findAgency("AG-CCS-CH").has_value());
    CHECK(cargado.packagesAtAgency("AG-VAL").size() == original.packagesAtAgency("AG-VAL").size());

    // Y el volcado es identico byte a byte, lo que cubre eventos y orden.
    REQUIRE(cargado.save(kFileB));
    CHECK(readFile(kFileA) == readFile(kFileB));

    removeFile(kFileA);
    removeFile(kFileB);
}

TEST_CASE("cargar dos veces el mismo archivo es idempotente (S4.2)")
{
    NodeDispatch app;
    buildState(app);
    REQUIRE(app.save(kFileA));

    NodeDispatch cargado;
    REQUIRE(cargado.load(kFileA));
    const std::int64_t ingresos = cargado.totalRevenueCents();
    const std::size_t total = cargado.packagesByStatus(PackageStatus::REGISTERED).size();

    REQUIRE(cargado.load(kFileA));
    CHECK(cargado.totalRevenueCents() == ingresos);
    CHECK(cargado.packagesByStatus(PackageStatus::REGISTERED).size() == total);
    CHECK(cargado.packagesAtAgency("AG-VAL").size() == app.packagesAtAgency("AG-VAL").size());

    removeFile(kFileA);
}

TEST_CASE("guardar dos veces sobre el mismo archivo lo reemplaza (S4.2)")
{
    const char* path = "nodedispatch_snapshot_overwrite.nd1";

    NodeDispatch app;
    buildState(app);
    REQUIRE(app.save(path));

    // Segundo guardado sobre un archivo que ya existe: debe reemplazarlo.
    REQUIRE(app.registerPackage(
        paquete("ND-EXTRA", "AG-VAL", PackageStatus::REGISTERED, 1795009999)));
    REQUIRE(app.save(path));

    NodeDispatch cargado;
    REQUIRE(cargado.load(path));
    CHECK(cargado.trackPackage("ND-EXTRA").has_value());
    CHECK(cargado.allPackages().size() == app.allPackages().size());

    removeFile(path);
}

TEST_CASE("una linea corrupta devuelve false sin cargar nada (S4.2)")
{
    NodeDispatch app;
    buildState(app);
    REQUIRE(app.save(kFileA));

    std::string contenido = readFile(kFileA);
    const std::size_t pos = contenido.find("PACKAGE|");
    REQUIRE(pos != std::string::npos);
    contenido.insert(pos, "BASURA|1|2\n");
    {
        std::ofstream out(kFileBad, std::ios::binary);
        out << contenido;
    }

    NodeDispatch destino;
    destino.addAgency(agencia("AG-FAKE", "No debe perderse"), "");

    CHECK_FALSE(destino.load(kFileBad));

    // El estado anterior sigue intacto: no se aplico nada.
    CHECK(destino.findAgency("AG-FAKE").has_value());
    CHECK(destino.packagesByStatus(PackageStatus::REGISTERED).is_empty());

    removeFile(kFileA);
    removeFile(kFileBad);
}

TEST_CASE("archivo inexistente y version desconocida se rechazan (S4.2)")
{
    NodeDispatch app;
    CHECK_FALSE(app.load("no_existe_este_archivo.nd1"));

    {
        std::ofstream out(kFileBad, std::ios::binary);
        out << "ND2\n";
    }
    CHECK_FALSE(app.load(kFileBad));
    removeFile(kFileBad);
}

} // TEST_SUITE

TEST_CASE("load rechaza dos agencias raiz y no deja estado parcial (issue #42)")
{
    const std::string path = "nodedispatch_snapshot_dos_raices.nd1";

    {
        std::ofstream out(path, std::ios::binary);
        out << "ND1\n";
        out << "AGENCY|\"AG-A\"|\"A\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "AGENCY|\"AG-B\"|\"B\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
    }

    NodeDispatch app;
    Agency previa;
    previa.id = "AG-PREVIA";
    previa.name = "Previa";
    REQUIRE(app.addAgency(previa, ""));

    CHECK(app.load(path) == false);

    // El estado anterior sigue intacto: ni se vacio ni quedo a medias.
    CHECK(app.findAgency("AG-PREVIA").has_value());
    CHECK(app.findAgency("AG-A").has_value() == false);
    CHECK(app.findAgency("AG-B").has_value() == false);

    std::remove(path.c_str());
}

TEST_CASE("load rechaza un DELIVERED impago y no deja estado parcial (S4.2)")
{
    const std::string path = "nodedispatch_snapshot_cod_impago.nd1";

    {
        std::ofstream out(path, std::ios::binary);
        out << "ND1\n";
        out << "AGENCY|\"AG-A\"|\"A\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-1\"|\"Ana\"|\"Perez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-2\"|\"Luis\"|\"Gomez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "PACKAGE|\"ND-1\"|\"V-1\"|\"V-2\"|\"AG-A\"|1.5|1000|0|"
               "CASH_ON_DELIVERY|PENDING|AGENCY_PICKUP|STANDARD|DELIVERED|NONE|100|100\n";
    }

    NodeDispatch app;
    Agency previa;
    previa.id = "AG-PREVIA";
    previa.name = "Previa";
    REQUIRE(app.addAgency(previa, ""));

    CHECK_FALSE(app.load(path));

    // El estado anterior sigue intacto: no se aplico nada.
    CHECK(app.findAgency("AG-PREVIA").has_value());
    CHECK_FALSE(app.findAgency("AG-A").has_value());
    CHECK_FALSE(app.trackPackage("ND-1").has_value());

    std::remove(path.c_str());
}

TEST_CASE("el snapshot conserva la sede de cada evento (S4.10)")
{
    const std::string path = "nodedispatch_snapshot_evento_sede.nd1";

    NodeDispatch app;
    REQUIRE(app.addAgency(agencia("AG-A", "A"), ""));
    REQUIRE(app.addAgency(agencia("AG-B", "B"), "AG-A"));
    REQUIRE(app.registerClient(cliente("V-1", "Ana")));
    REQUIRE(app.registerClient(cliente("V-2", "Luis")));
    REQUIRE(app.registerPackage(
        paquete("ND-1", "AG-B", PackageStatus::REGISTERED, 100)));
    REQUIRE(app.scanPackage("ND-1", "AG-A"));
    REQUIRE(app.scanPackage("ND-1", "AG-B"));
    REQUIRE(app.save(path));

    NodeDispatch loaded;
    REQUIRE(loaded.load(path));

    const auto history = loaded.packageHistory("ND-1");
    REQUIRE(history.size() == 3);
    CHECK(history[1].agencyId == "AG-A");
    CHECK(history[2].agencyId == "AG-B");

    std::remove(path.c_str());
}

TEST_CASE("load acepta eventos del formato anterior sin sede (S4.10)")
{
    const std::string path = "nodedispatch_snapshot_evento_viejo.nd1";

    {
        std::ofstream out(path, std::ios::binary);
        out << "ND1\n";
        out << "AGENCY|\"AG-A\"|\"A\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-1\"|\"Ana\"|\"Perez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-2\"|\"Luis\"|\"Gomez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "PACKAGE|\"ND-1\"|\"V-1\"|\"V-2\"|\"AG-A\"|1.5|1000|0|"
               "PREPAID|PAID|AGENCY_PICKUP|STANDARD|REGISTERED|NONE|100|100\n";
        out << "EVENT|\"ND-1\"|REGISTERED|100|\"Alta en el sistema\"\n";
    }

    NodeDispatch app;
    REQUIRE(app.load(path));

    const auto history = app.packageHistory("ND-1");
    REQUIRE(history.size() == 1);
    CHECK(history[0].note == "Alta en el sistema");
    CHECK(history[0].agencyId.empty());

    std::remove(path.c_str());
}

// std::quoted escapa '"' y '\\', no '\n': un texto con salto de linea se
// guardaba literal, partia el registro en dos y load() ya no releia el archivo.
TEST_CASE("rechaza textos con caracteres de control y el snapshot sigue entero (S4.10)")
{
    const std::string path = "nodedispatch_snapshot_control.nd1";

    NodeDispatch app;
    REQUIRE(app.addAgency(agencia("AG-A", "A"), ""));
    REQUIRE(app.registerClient(cliente("V-1", "Ana")));
    REQUIRE(app.registerClient(cliente("V-2", "Luis")));

    Client conSalto = cliente("V-3", "Ana\nMaria");
    CHECK_FALSE(app.registerClient(conSalto));

    Client conTab = cliente("V-4", "Ana");
    conTab.address.city = "Cara\tcas";
    CHECK_FALSE(app.registerClient(conTab));

    Client editado = cliente("V-1", "Ana");
    editado.lastName = "Perez\nSoto";
    CHECK_FALSE(app.updateClient(editado));

    Agency conSaltoAgencia = agencia("AG-B", "B\nC");
    CHECK_FALSE(app.addAgency(conSaltoAgencia, "AG-A"));
    CHECK_FALSE(app.renameAgency("AG-A", "A\nB", Address{}));

    CHECK_FALSE(app.registerPackage(
        paquete("ND-1\nX", "AG-A", PackageStatus::REGISTERED, 100)));

    // Nada de lo rechazado entro, y el archivo se relee sin perder registros.
    REQUIRE(app.save(path));

    NodeDispatch loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.listClients().size() == 2);
    CHECK(loaded.listAgencies().size() == 1);

    const auto ana = loaded.findClient("V-1");
    REQUIRE(ana.has_value());
    CHECK(ana->lastName == "Perez");

    std::remove(path.c_str());
}

TEST_CASE("round-trip: barra invertida y comillas en un campo (S4.2)")
{
    NodeDispatch original;
    Agency agency;
    agency.id = "AG-RARA";
    agency.name = "Barra \\ y \"comillas\"";
    REQUIRE(original.addAgency(agency, ""));
    REQUIRE(original.save(kFileA));

    NodeDispatch cargado;
    REQUIRE(cargado.load(kFileA));

    const auto leida = cargado.findAgency("AG-RARA");
    REQUIRE(leida.has_value());
    CHECK(leida->name == agency.name);

    // Y el volcado sigue siendo estable byte a byte.
    REQUIRE(cargado.save(kFileB));
    CHECK(readFile(kFileA) == readFile(kFileB));

    removeFile(kFileA);
    removeFile(kFileB);
}

// --- issue #71: peso no finito ------------------------------------------------

TEST_CASE("registrar con peso no finito se rechaza (issue #71)")
{
    NodeDispatch app;
    Agency agencia;
    agencia.id = "AG-INF";
    agencia.name = "Inf";
    REQUIRE(app.addAgency(agencia, ""));

    Client cliente;
    cliente.nationalId = "V-INF-1";
    cliente.firstName = "Ana";
    REQUIRE(app.registerClient(cliente));
    cliente.nationalId = "V-INF-2";
    cliente.firstName = "Luis";
    REQUIRE(app.registerClient(cliente));

    const double valores[] = {std::numeric_limits<double>::infinity(),
                              -std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()};

    for (std::size_t i = 0; i < 3; ++i)
    {
        Package paquete;
        paquete.trackingCode = "ND-INF-" + std::to_string(i);
        paquete.senderId = "V-INF-1";
        paquete.receiverId = "V-INF-2";
        paquete.targetAgencyId = "AG-INF";
        paquete.weightKg = valores[i];
        paquete.baseCents = 1000;

        CHECK_FALSE(app.registerPackage(paquete));
        CHECK_FALSE(app.trackPackage(paquete.trackingCode).has_value());
    }
}

TEST_CASE("load rechaza un snapshot con peso infinito y no toca el estado (issue #71)")
{
    const std::string path = "nodedispatch_snapshot_peso_inf.nd1";

    {
        std::ofstream out(path, std::ios::binary);
        out << "ND1\n";
        out << "AGENCY|\"AG-INF\"|\"Inf\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-1\"|\"Ana\"|\"Perez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "CLIENT|\"V-2\"|\"Luis\"|\"Perez\"|\"\"|\"\"|\"\"|\"\"|\"\"\n";
        out << "PACKAGE|\"ND-INF\"|\"V-1\"|\"V-2\"|\"AG-INF\"|inf|1000|0|"
               "PREPAID|PAID|AGENCY_PICKUP|STANDARD|REGISTERED|NONE|100|100\n";
    }

    NodeDispatch app;
    Agency previa;
    previa.id = "AG-PREVIA";
    previa.name = "Previa";
    REQUIRE(app.addAgency(previa, ""));

    CHECK_FALSE(app.load(path));

    // El estado anterior queda intacto: ni se vacia ni queda a medias.
    CHECK(app.findAgency("AG-PREVIA").has_value());
    CHECK_FALSE(app.findAgency("AG-INF").has_value());

    std::remove(path.c_str());
}
