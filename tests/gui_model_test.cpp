// -----------------------------------------------------------------------------
// NodeDispatch - Tests del modelo de presentacion (S4.1)
// -----------------------------------------------------------------------------

#include "gui_model.hpp"

#include <doctest/doctest.h>

using nodedispatch::GuiAction;
using nodedispatch::GuiModel;
using nodedispatch::PackageRow;

TEST_CASE("gui_model arbol usa la fachada (S4.1)")
{
    GuiModel model;
    const std::string tree = model.agencyTree();
    CHECK(tree.find("Caracas") != std::string::npos);
    CHECK(tree.find("Chacao") != std::string::npos);
    CHECK(tree.find("Baruta") != std::string::npos);
    CHECK(tree.find("El Cafetal") != std::string::npos);
    CHECK(tree.find("Valencia") != std::string::npos);
    CHECK(tree.find("  Chacao") != std::string::npos);
    CHECK(tree.find("    El Cafetal") != std::string::npos);
}

TEST_CASE("gui_model registro normaliza el pago (S4.1)")
{
    GuiModel model;

    // PREPAID -> PAID, retiro en agencia.
    const std::string r1 = model.registerPackage(
        "ND-TEST-001", "AG-CCS-CH", "V-1", "V-2", 1.0, 1000, false, false, 1);
    CHECK(r1 == "OK: ND-TEST-001 registrado");

    const std::string t1 = model.track("ND-TEST-001");
    CHECK(t1.find("Pagado") != std::string::npos);
    CHECK(t1.find("10,00") != std::string::npos);
    CHECK(t1.find("Retiro en agencia") != std::string::npos);

    // Cobro destino a domicilio -> pendiente con recargo de 300.
    const std::string r2 = model.registerPackage(
        "ND-TEST-002", "AG-CCS-CH", "V-1", "V-2", 2.0, 2000, true, true, 2);
    CHECK(r2 == "OK: ND-TEST-002 registrado");

    const std::string t2 = model.track("ND-TEST-002");
    CHECK(t2.find("Pago pendiente") != std::string::npos);
    CHECK(t2.find("23,00") != std::string::npos); // 2000 + 300
}

TEST_CASE("gui_model exige clientes registrados y nivel valido (S4.1)")
{
    GuiModel model;

    CHECK(model.registerPackage("ND-TEST-004", "AG-CCS-CH", "V-404", "V-2", 1.0,
                                1000, false, false, 1)
              .find("no existe el remitente") != std::string::npos);

    CHECK(model.registerPackage("ND-TEST-005", "AG-CCS-CH", "V-1", "V-2", 1.0,
                                1000, false, false, 7)
              .find("nivel invalido") != std::string::npos);

    CHECK(model.registerPackage("ND-TEST-006", "AG-CCS-CH", "V-1", "V-2", 0.0,
                                1000, false, false, 1)
              .find("peso") != std::string::npos);

    CHECK(model.track("ND-TEST-004").find("No existe") != std::string::npos);
}

TEST_CASE("gui_model edita un cliente sin tocar la cedula (S4.1)")
{
    GuiModel model;

    CHECK(model.editClient("V-1", "Ana Maria", "Perez", "0412-1111111",
                           "Calle Nueva")
              .find("OK") != std::string::npos);

    const Designar::DynArray<nodedispatch::ClientRow> rows = model.clients();
    bool found = false;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        if (rows[i].nationalId == "V-1")
        {
            found = true;
            CHECK(rows[i].firstName == "Ana Maria");
            CHECK(rows[i].phone == "0412-1111111");
        }
    }
    CHECK(found);
    CHECK(model.editClient("V-404", "Nadie", "", "", "").find("ERROR") !=
          std::string::npos);
}

TEST_CASE("gui_model crea y renombra agencias sin mover el arbol (S4.1)")
{
    GuiModel model;

    CHECK(model.addAgency("AG-NUEVA", "Sede Nueva", "AG-CCS").find("OK") !=
          std::string::npos);
    CHECK(model.addAgency("AG-NUEVA", "Otra", "AG-CCS").find("ERROR") !=
          std::string::npos);
    CHECK(model.addAgency("AG-HUERFANA", "Huerfana", "AG-404").find("ERROR") !=
          std::string::npos);

    CHECK(model.renameAgency("AG-NUEVA", "Sede Renombrada").find("OK") !=
          std::string::npos);

    bool found = false;
    const Designar::DynArray<nodedispatch::AgencyRow> agencies = model.agencies();
    for (std::size_t i = 0; i < agencies.size(); ++i)
    {
        if (agencies[i].id == "AG-NUEVA")
        {
            found = true;
            CHECK(agencies[i].name == "Sede Renombrada");
            CHECK(agencies[i].parentId == "AG-CCS");
        }
    }
    CHECK(found);
}

TEST_CASE("gui_model escaneo y linea de tiempo (S4.1)")
{
    GuiModel model;
    REQUIRE(model.registerPackage("ND-TEST-007", "AG-CCS-CH", "V-1", "V-2", 1.0,
                                  1000, false, false, 1)
                .find("OK") == 0);

    CHECK(model.scan("ND-TEST-007", "AG-CCS").find("salio de AG-CCS") !=
          std::string::npos);
    CHECK(model.scan("ND-TEST-007", "AG-CCS-CH").find("llego a AG-CCS-CH") !=
          std::string::npos);
    CHECK(model.scan("ND-TEST-007", "AG-CCS-CH").find("ERROR") !=
          std::string::npos);

    const Designar::DynArray<nodedispatch::HistoryRow> history =
        model.history("ND-TEST-007");
    REQUIRE(history.size() == 3);
    CHECK(history[1].agency == "AG-CCS");
    CHECK(history[2].agency == "AG-CCS-CH");
    CHECK(history[2].status == "En agencia");
}

TEST_CASE("gui_model despacho respeta prioridad y la regla COD (S4.1)")
{
    GuiModel model;

    // La semilla deja un EXPRESS prepago y un COD PRIORITY en AG-CCS-CH.
    CHECK(model.dispatch("AG-CCS-CH").find("ND-20260101-000001 entregado") !=
          std::string::npos);
    CHECK(model.dispatch("AG-CCS-CH").find("ND-20260101-000002 salio a reparto") !=
          std::string::npos);

    // El COD no se entrega sin cobrar; se cobra y entonces si.
    CHECK(model.operate("ND-20260101-000002", GuiAction::DELIVER).find(
              "cobro destino sin pagar") != std::string::npos);
    CHECK(model.operate("ND-20260101-000002", GuiAction::MARK_PAID).find("OK") == 0);
    CHECK(model.operate("ND-20260101-000002", GuiAction::DELIVER).find("OK") == 0);

    CHECK(model.dispatch("AG-CCS-CH").find("no hay paquetes") !=
          std::string::npos);
}

TEST_CASE("gui_model genera codigos libres (S4.1)")
{
    GuiModel model;
    const std::string code = model.generateTrackingCode();
    CHECK(code.rfind("ND-", 0) == 0);
    CHECK(model.track(code).find("No existe") != std::string::npos);

    const std::string other = model.generateTrackingCode();
    CHECK(other != code);
}

TEST_CASE("gui_model peekTrackingCode es idempotente (S4.1)")
{
    GuiModel model;
    const std::string first = model.peekTrackingCode();
    CHECK(first.rfind("ND-", 0) == 0);
    CHECK(model.peekTrackingCode() == first);
}

TEST_CASE("gui_model peekTrackingCode avanza solo al registrar (S4.1)")
{
    GuiModel model;
    const std::string first = model.peekTrackingCode();
    REQUIRE(model.registerPackage(first, "AG-CCS-CH", "V-1", "V-2", 1.0, 1000,
                                  false, false, 1)
                .rfind("OK", 0) == 0);

    const std::string next = model.peekTrackingCode();
    CHECK(next != first);
    // Mismo dia y secuencia siguiente: ...000001 -> ...000002.
    CHECK(next.substr(0, next.size() - 6) == first.substr(0, first.size() - 6));
    CHECK(std::stoi(next.substr(next.size() - 6)) ==
          std::stoi(first.substr(first.size() - 6)) + 1);
}

TEST_CASE("gui_model peekTrackingCode salta los codigos ocupados (S4.1)")
{
    GuiModel model;
    const std::string first = model.peekTrackingCode();
    REQUIRE(model.registerPackage(first, "AG-CCS-CH", "V-1", "V-2", 1.0, 1000,
                                  false, false, 1)
                .rfind("OK", 0) == 0);

    // El segundo se registra a mano: el generador aun no lo ha consumido.
    const std::string second = model.peekTrackingCode();
    REQUIRE(model.registerPackage(second, "AG-CCS-CH", "V-1", "V-2", 1.0, 1000,
                                  false, false, 1)
                .rfind("OK", 0) == 0);

    const std::string third = model.peekTrackingCode();
    CHECK(third != second);
    CHECK(third.substr(0, third.size() - 6) ==
          second.substr(0, second.size() - 6));
    CHECK(std::stoi(third.substr(third.size() - 6)) ==
          std::stoi(second.substr(second.size() - 6)) + 1);
}

TEST_CASE("gui_model reportes cuadran (S4.1)")
{
    GuiModel model;

    CHECK(model.revenue() == "15,00");

    std::string states;
    const Designar::DynArray<std::string> counts = model.statusCounts();
    for (std::size_t i = 0; i < counts.size(); ++i)
    {
        states += counts[i] + " ";
    }
    CHECK(states.find("En agencia: 2") != std::string::npos);

    std::string agencies;
    const Designar::DynArray<std::string> totals = model.agencyTotals();
    for (std::size_t i = 0; i < totals.size(); ++i)
    {
        agencies += totals[i] + " ";
    }
    CHECK(agencies.find("AG-CCS-CH") != std::string::npos);
    CHECK(agencies.find("2 paquetes") != std::string::npos);
}

TEST_CASE("gui_model reinicia la semilla (S4.1)")
{
    GuiModel model;
    model.registerPackage("ND-TEST-008", "AG-CCS-CH", "V-1", "V-2", 1.0, 1000,
                          false, false, 1);
    CHECK(model.packages().size() == 3);

    model.resetSeed();
    CHECK(model.clients().size() == 3);
    CHECK(model.packages().size() == 2);
    CHECK(model.track("ND-TEST-008").find("No existe") != std::string::npos);
}

TEST_CASE("gui_model resetSeed vuelve a la semilla exacta (S4.1)")
{
    GuiModel model;
    // Estado inicial: 5 agencias, 3 clientes, 2 paquetes
    CHECK(model.agencies().size() == 5);
    CHECK(model.clients().size() == 3);
    CHECK(model.packages().size() == 2);

    // Modificar el estado
    model.registerPackage("ND-TEST-001", "AG-CCS-CH", "V-1", "V-2", 1.0, 1000,
                          false, false, 1);
    model.registerPackage("ND-TEST-002", "AG-CCS", "V-1", "V-3", 2.0, 2000,
                          true, true, 2);
    CHECK(model.packages().size() == 4);
    CHECK(model.clients().size() == 3); // clientes no cambian
    CHECK(model.agencies().size() == 5); // agencias no cambian

    // Reset a semilla
    model.resetSeed();

    // Verificar estado semilla exacto
    CHECK(model.agencies().size() == 5);
    CHECK(model.clients().size() == 3);
    CHECK(model.packages().size() == 2);

    // Verificar códigos y estados deterministas de la semilla
    const auto pkgs = model.packages();
    bool found1 = false, found2 = false;
    for (std::size_t i = 0; i < pkgs.size(); ++i)
    {
        if (pkgs[i].code == "ND-20260101-000001")
        {
            CHECK(pkgs[i].status == "En agencia");
            CHECK(pkgs[i].payment == "Pagado");
            found1 = true;
        }
        else if (pkgs[i].code == "ND-20260101-000002")
        {
            CHECK(pkgs[i].status == "En agencia");
            CHECK(pkgs[i].payment == "Pago pendiente");
            found2 = true;
        }
    }
    CHECK(found1);
    CHECK(found2);
}

TEST_CASE("gui_model rastrear un codigo desconocido no lanza (S4.1)")
{
    GuiModel model;
    CHECK(model.track("ND-NO-EXISTE").find("No existe") != std::string::npos);
    CHECK(model.history("ND-NO-EXISTE").size() == 0);
}
