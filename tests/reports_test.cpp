// -----------------------------------------------------------------------------
// NodeDispatch - Reportes y totales (S4.3)
//
// Los cuatro reportes se comprueban sobre un escenario con cifras conocidas, y
// el total de ingresos tiene que cuadrar con `totalRevenueCents` de la fachada.
// -----------------------------------------------------------------------------

#include <string>

#include <doctest/doctest.h>

#include "nodedispatch/reports.hpp"

using namespace nodedispatch;

namespace {

Client cliente(const std::string& id)
{
    Client client;
    client.nationalId = id;
    client.firstName = "Ana";
    client.lastName = "Perez";
    return client;
}

Agency agencia(const std::string& id)
{
    Agency agency;
    agency.id = id;
    agency.name = id;
    return agency;
}

Package paquete(const std::string& code, const std::string& agency,
                DeliveryMethod method, PackageStatus status, std::int64_t at)
{
    Package package;
    package.trackingCode = code;
    package.senderId = "V-1";
    package.receiverId = "V-2";
    package.targetAgencyId = agency;
    package.weightKg = 1.0;
    package.baseCents = 1000;
    package.deliverySurchargeCents = 250;
    package.paymentType = PaymentType::PREPAID;
    package.deliveryMethod = method;
    package.serviceLevel = ServiceLevel::STANDARD;
    package.status = status;
    package.createdAt = at;
    return package;
}

struct Fixture {
    NodeDispatch app;
    Fixture()
    {
        app.addAgency(agencia("AG-CCS"), "");
        app.addAgency(agencia("AG-VAL"), "AG-CCS");
        app.registerClient(cliente("V-1"));
        app.registerClient(cliente("V-2"));

        // AG-CCS: dos entregados (uno a domicilio) y uno en agencia.
        // Los paquetes se registran en REGISTERED y luego se transicionan.
        REQUIRE(app.registerPackage(paquete("ND-1", "AG-CCS",
                                            DeliveryMethod::HOME_DELIVERY,
                                            PackageStatus::REGISTERED,
                                            1795000001)));
        REQUIRE(app.updatePackageStatus("ND-1", PackageStatus::IN_TRANSIT));
        REQUIRE(app.updatePackageStatus("ND-1", PackageStatus::AT_LOCAL_AGENCY));
        REQUIRE(app.updatePackageStatus("ND-1", PackageStatus::OUT_FOR_DELIVERY));
        REQUIRE(app.updatePackageStatus("ND-1", PackageStatus::DELIVERED));

        REQUIRE(app.registerPackage(paquete("ND-2", "AG-CCS",
                                            DeliveryMethod::AGENCY_PICKUP,
                                            PackageStatus::REGISTERED,
                                            1795000002)));
        REQUIRE(app.updatePackageStatus("ND-2", PackageStatus::IN_TRANSIT));
        REQUIRE(app.updatePackageStatus("ND-2", PackageStatus::AT_LOCAL_AGENCY));
        REQUIRE(app.updatePackageStatus("ND-2", PackageStatus::DELIVERED));

        REQUIRE(app.registerPackage(paquete("ND-3", "AG-CCS",
                                            DeliveryMethod::AGENCY_PICKUP,
                                            PackageStatus::REGISTERED,
                                            1795000003)));
        REQUIRE(app.updatePackageStatus("ND-3", PackageStatus::IN_TRANSIT));
        REQUIRE(app.updatePackageStatus("ND-3", PackageStatus::AT_LOCAL_AGENCY));

        // AG-VAL: uno en transito.
        REQUIRE(app.registerPackage(paquete("ND-4", "AG-VAL",
                                            DeliveryMethod::HOME_DELIVERY,
                                            PackageStatus::REGISTERED,
                                            1795000004)));
        REQUIRE(app.updatePackageStatus("ND-4", PackageStatus::IN_TRANSIT));
    }
};

} // namespace

TEST_SUITE("dominio/reportes") {

TEST_CASE("reporte 1: paquetes por estado (S4.3)")
{
    Fixture f;
    Reports r(f.app);

    CHECK(r.countByStatus(PackageStatus::DELIVERED) == 2);
    CHECK(r.countByStatus(PackageStatus::AT_LOCAL_AGENCY) == 1);
    CHECK(r.countByStatus(PackageStatus::IN_TRANSIT) == 1);
    CHECK(r.countByStatus(PackageStatus::RETURNED) == 0);
}

TEST_CASE("reporte 2: por agencia, con entregados e ingresos (S4.3)")
{
    Fixture f;
    Reports r(f.app);

    const auto porAgencia = r.byAgency();
    REQUIRE(porAgencia.size() == 2);
    CHECK(porAgencia[0].agencyId == "AG-CCS");
    CHECK(porAgencia[1].agencyId == "AG-VAL");

    CHECK(porAgencia[0].packages == 3);
    CHECK(porAgencia[0].delivered == 2);
    // 1250 (domicilio) + 1000 (retiro) + 1000 (en agencia, prepago ya cobrado)
    CHECK(porAgencia[0].revenueCents == 3250);

    CHECK(porAgencia[1].packages == 1);
    CHECK(porAgencia[1].delivered == 0);
    CHECK(porAgencia[1].revenueCents == 1250);
}

TEST_CASE("reporte 3: los ingresos cuadran con la fachada (S4.3)")
{
    Fixture f;
    Reports r(f.app);

    CHECK(r.revenueCents() == f.app.totalRevenueCents());
    CHECK(r.revenueCents() == 4500);
}

TEST_CASE("reporte 4: entregas a domicilio completadas (S4.3)")
{
    Fixture f;
    Reports r(f.app);

    // ND-1 (domicilio, entregado) cuenta; ND-4 es a domicilio pero esta en
    // transito, y ND-2 se entrego en agencia.
    CHECK(r.homeDeliveries() == 1);
}

} // TEST_SUITE
