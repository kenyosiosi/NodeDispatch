// -----------------------------------------------------------------------------
// NodeDispatch - Clientes editables, agencias renombrables y trazabilidad (S4.10)
//
// Cubre lo que la GUI necesita y la fachada no tenia: corregir los datos de un
// cliente sin tocar la cedula, renombrar una agencia sin moverla en el arbol,
// escanear un paquete en una sede y leer su historial con la sede de cada
// evento.
// -----------------------------------------------------------------------------

#include <doctest/doctest.h>

#include "nodedispatch/node_dispatch.hpp"

using namespace nodedispatch;

namespace {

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

Package paquete(const std::string& code, const std::string& destino)
{
    Package package;
    package.trackingCode = code;
    package.senderId = "V-1";
    package.receiverId = "V-2";
    package.targetAgencyId = destino;
    package.weightKg = 1.5;
    package.baseCents = 1000;
    package.deliveryMethod = DeliveryMethod::AGENCY_PICKUP;
    package.paymentType = PaymentType::PREPAID;
    package.serviceLevel = ServiceLevel::STANDARD;
    return package;
}

// Dos agencias (origen y destino) y dos clientes. Los paquetes los añade cada
// caso segun lo que quiera probar.
void base(NodeDispatch& app)
{
    app.addAgency(agencia("AG-A", "Agencia A"), "");
    app.addAgency(agencia("AG-B", "Agencia B"), "AG-A");
    app.registerClient(cliente("V-1", "Ana"));
    app.registerClient(cliente("V-2", "Luis"));
}

} // namespace

TEST_SUITE("dominio/trazabilidad") {

TEST_CASE("editar un cliente corrige sus datos sin cambiar la cedula (S4.10)")
{
    NodeDispatch app;
    base(app);

    Client corregido = cliente("V-1", "Ana Maria");
    corregido.phone = "+58-414-9999999";
    CHECK(app.updateClient(corregido));

    const auto found = app.findClient("V-1");
    REQUIRE(found.has_value());
    CHECK(found->firstName == "Ana Maria");
    CHECK(found->phone == "+58-414-9999999");

    // Sigue habiendo dos clientes: editar no inserta ni duplica.
    CHECK(app.listClients().size() == 2);
}

TEST_CASE("editar un cliente inexistente o sin cedula se rechaza (S4.10)")
{
    NodeDispatch app;
    base(app);

    CHECK_FALSE(app.updateClient(cliente("V-404", "Nadie")));
    CHECK_FALSE(app.updateClient(cliente("", "Sin cedula")));
    CHECK(app.listClients().size() == 2);
}

TEST_CASE("renombrar una agencia conserva id, padre e hijos (S4.10)")
{
    NodeDispatch app;
    base(app);

    Address nueva;
    nueva.state = "Miranda";
    nueva.city = "Chacao";
    nueva.exactAddress = "Calle 4";
    nueva.postalCode = "1060";

    CHECK(app.renameAgency("AG-A", "Agencia Caracas", nueva));

    const auto renamed = app.findAgency("AG-A");
    REQUIRE(renamed.has_value());
    CHECK(renamed->name == "Agencia Caracas");
    CHECK(renamed->location.city == "Chacao");
    CHECK(renamed->id == "AG-A");

    // El arbol sigue igual: AG-B conserva su padre.
    const auto child = app.findAgency("AG-B");
    REQUIRE(child.has_value());
    CHECK(child->parentId == "AG-A");
    CHECK(app.listAgencies().size() == 2);

    CHECK_FALSE(app.renameAgency("AG-404", "Fantasma", nueva));
    CHECK_FALSE(app.renameAgency("AG-A", "", nueva));
}

TEST_CASE("el escaneo lleva el paquete del origen al destino y se puede entregar (S4.10)")
{
    NodeDispatch app;
    base(app);
    REQUIRE(app.registerPackage(paquete("ND-1", "AG-B")));

    // Primer escaneo: sale de la sede y queda en transito.
    CHECK(app.scanPackage("ND-1", "AG-A"));
    auto package = app.trackPackage("ND-1");
    REQUIRE(package.has_value());
    CHECK(package->status == PackageStatus::IN_TRANSIT);

    // Escaneo en la agencia destino: queda disponible para despacho.
    CHECK(app.scanPackage("ND-1", "AG-B"));
    package = app.trackPackage("ND-1");
    REQUIRE(package.has_value());
    CHECK(package->status == PackageStatus::AT_LOCAL_AGENCY);
    CHECK(app.packagesAtAgency("AG-B").size() == 1);

    // Retiro en agencia y prepago: el despacho cierra la entrega.
    const auto delivered = app.dispatchNextPackage("AG-B");
    REQUIRE(delivered.has_value());
    CHECK(delivered->status == PackageStatus::DELIVERED);
    CHECK(app.packagesAtAgency("AG-B").size() == 0);
}

TEST_CASE("un escaneo intermedio solo deja rastro en el historial (S4.10)")
{
    NodeDispatch app;
    base(app);
    app.addAgency(agencia("AG-C", "Agencia C"), "AG-A");
    REQUIRE(app.registerPackage(paquete("ND-2", "AG-B")));

    CHECK(app.scanPackage("ND-2", "AG-A"));
    CHECK(app.scanPackage("ND-2", "AG-C"));

    // Sigue en transito: pasar por una sede no es llegar.
    const auto package = app.trackPackage("ND-2");
    REQUIRE(package.has_value());
    CHECK(package->status == PackageStatus::IN_TRANSIT);

    const auto history = app.packageHistory("ND-2");
    REQUIRE(history.size() == 3); // alta + salida + paso
    CHECK(history[2].status == PackageStatus::IN_TRANSIT);
    CHECK(history[2].agencyId == "AG-C");
}

TEST_CASE("el escaneo rechaza agencia, codigo y estado invalidos (S4.10)")
{
    NodeDispatch app;
    base(app);
    REQUIRE(app.registerPackage(paquete("ND-3", "AG-B")));

    CHECK_FALSE(app.scanPackage("ND-404", "AG-A"));  // codigo inexistente
    CHECK_FALSE(app.scanPackage("ND-3", "AG-404"));  // sede inexistente
    CHECK_FALSE(app.scanPackage("", "AG-A"));
    CHECK_FALSE(app.scanPackage("ND-3", ""));

    // Ya en destino: un segundo escaneo no cambia nada.
    CHECK(app.scanPackage("ND-3", "AG-A"));
    CHECK(app.scanPackage("ND-3", "AG-B"));
    CHECK_FALSE(app.scanPackage("ND-3", "AG-B"));
}

TEST_CASE("el historial guarda la sede de cada evento (S4.10)")
{
    NodeDispatch app;
    base(app);
    REQUIRE(app.registerPackage(paquete("ND-4", "AG-B")));
    CHECK(app.scanPackage("ND-4", "AG-A"));
    CHECK(app.scanPackage("ND-4", "AG-B"));

    const auto history = app.packageHistory("ND-4");
    REQUIRE(history.size() == 3);

    CHECK(history[0].note == "Alta en el sistema");
    CHECK(history[0].agencyId.empty());
    CHECK(history[1].agencyId == "AG-A");
    CHECK(history[2].agencyId == "AG-B");
    CHECK(history[2].status == PackageStatus::AT_LOCAL_AGENCY);

    // Filtra por paquete: otro codigo no aparece.
    CHECK(app.packageHistory("ND-404").size() == 0);
}

} // TEST_SUITE
