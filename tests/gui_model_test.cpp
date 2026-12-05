// -----------------------------------------------------------------------------
// NodeDispatch - Tests del modelo de presentacion (S4.1)
// -----------------------------------------------------------------------------

#include "gui_model.hpp"

#include <doctest/doctest.h>

TEST_CASE("gui_model arbol usa la fachada (S4.1)")
{
    nodedispatch::GuiModel model;
    const std::string tree = model.agencyTree();
    CHECK(tree.find("Caracas") != std::string::npos);
    CHECK(tree.find("Chacao") != std::string::npos);
    CHECK(tree.find("Baruta") != std::string::npos);
    CHECK(tree.find("El Cafetal") != std::string::npos);
    CHECK(tree.find("Valencia") != std::string::npos);
    // Indentacion: Chacao/Baruta a 2 espacios, El Cafetal a 4.
    CHECK(tree.find("  Chacao") != std::string::npos);
    CHECK(tree.find("  Baruta") != std::string::npos);
    CHECK(tree.find("    El Cafetal") != std::string::npos);
}

TEST_CASE("gui_model registro normaliza pago (S4.1)")
{
    nodedispatch::GuiModel model;
    // PREPAID -> PAID
    const std::string r1 = model.registerPackage(
        "ND-TEST-001", "AG-CCS-CH", "V-99", "V-98", 1000, false, false, 1);
    CHECK(r1 == "OK ND-TEST-001");
    // COD HOME -> PENDING con recargo de 300.
    const std::string r2 = model.registerPackage(
        "ND-TEST-002", "AG-CCS-CH", "V-99", "V-98", 2000, true, true, 2);
    CHECK(r2 == "OK ND-TEST-002");

    const std::string t1 = model.track("ND-TEST-001");
    CHECK(t1.find("pago=PAID") != std::string::npos);
    CHECK(t1.find("totalCents=1000") != std::string::npos);

    const std::string t2 = model.track("ND-TEST-002");
    CHECK(t2.find("pago=PENDING") != std::string::npos);
    CHECK(t2.find("totalCents=2300") != std::string::npos); // 2000 + 300
}

TEST_CASE("gui_model rechaza nivel de servicio invalido (S4.1)")
{
    nodedispatch::GuiModel model;
    const std::string bad = model.registerPackage(
        "ND-TEST-004", "AG-CCS-CH", "V-99", "V-98", 1000, false, false, 7);
    CHECK(bad.find("ERROR") != std::string::npos);
    // No quedo registrado.
    CHECK(model.track("ND-TEST-004").find("ERROR") != std::string::npos);
}

TEST_CASE("gui_model track desconocido no lanza (S4.1)")
{
    nodedispatch::GuiModel model;
    const std::string t = model.track("ND-NO-EXISTE");
    CHECK(t.find("ERROR") != std::string::npos);
}

TEST_CASE("gui_model despacho respeta prioridad y no entrega COD impago (S4.1)")
{
    nodedispatch::GuiModel model;
    // Semilla en AG-CCS-CH: ND-2026000001 PREPAID EXPRESS (AGENCY) y
    // ND-2026000002 COD HOME PRIORITY (PENDING).
    // 1) Sale primero el EXPRESS por prioridad y se entrega (pago valido).
    const std::string d1 = model.dispatch("AG-CCS-CH");
    CHECK(d1.find("DESPACHADO ND-2026000001") != std::string::npos);
    CHECK(d1.find("estado=DELIVERED") != std::string::npos);

    // 2) El COD puede salir a reparto, pero NO entregarse mientras no se cobre.
    const std::string d2 = model.dispatch("AG-CCS-CH");
    CHECK(d2.find("DESPACHADO ND-2026000002") != std::string::npos);
    CHECK(d2.find("estado=OUT_FOR_DELIVERY") != std::string::npos);
    CHECK(d2.find("pago=PENDING") != std::string::npos);

    // 3) Cola vacia.
    const std::string d3 = model.dispatch("AG-CCS-CH");
    CHECK(d3.find("ERROR") != std::string::npos);
    CHECK(d3.find("no hay paquetes despachables") != std::string::npos);
}

TEST_CASE("gui_model reportes cuadran (S4.1)")
{
    nodedispatch::GuiModel model;
    // Ingresos: solo el PREPAID de la semilla esta PAID (1500).
    CHECK(model.revenueReport() == "ingresosCents=1500");

    // Un PREPAID nuevo suma 1000 mas.
    model.registerPackage("ND-TEST-003", "AG-CCS-CH", "V-99", "V-98", 1000, false, false, 3);
    CHECK(model.revenueReport() == "ingresosCents=2500");

    // Estado: los dos de la semilla estan AT_LOCAL_AGENCY y el nuevo REGISTERED.
    const std::string st = model.statusReport();
    CHECK(st.find("REGISTERED=1") != std::string::npos);
    CHECK(st.find("AT_LOCAL_AGENCY=2") != std::string::npos);

    // Reporte por agencia: total histórico (incluye los REGISTERED dirigidos a
    // ella) y entregados, no solo el inventario físico.
    const std::string ag = model.agencyReport("AG-CCS-CH");
    CHECK(ag.find("total=3") != std::string::npos);
    CHECK(ag.find("entregados=0") != std::string::npos);
}

TEST_CASE("gui_model agencyReport cuenta entregados tras despachar (S4.1)")
{
    nodedispatch::GuiModel model;
    // Antes de despachar: 2 paquetes dirigidos a AG-CCS-CH, ninguno entregado.
    CHECK(model.agencyReport("AG-CCS-CH").find("total=2") != std::string::npos);
    CHECK(model.agencyReport("AG-CCS-CH").find("entregados=0") != std::string::npos);

    // El EXPRESS PREPAID se entrega: sale del inventario pero sigue contando.
    const std::string d = model.dispatch("AG-CCS-CH");
    CHECK(d.find("estado=DELIVERED") != std::string::npos);

    const std::string ag = model.agencyReport("AG-CCS-CH");
    CHECK(ag.find("total=2") != std::string::npos);
    CHECK(ag.find("entregados=1") != std::string::npos);
}

TEST_CASE("gui_model agencyReport de agencia sin paquetes da cero (S4.1)")
{
    nodedispatch::GuiModel model;
    const std::string ag = model.agencyReport("AG-VAL");
    CHECK(ag.find("total=0") != std::string::npos);
    CHECK(ag.find("entregados=0") != std::string::npos);
}
