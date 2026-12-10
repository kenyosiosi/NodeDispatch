// -----------------------------------------------------------------------------
// NodeDispatch - Interfaz grafica (SFML 2.6)
//
// Siete pantallas conectadas a la fachada a traves de GuiModel: registrar,
// clientes, agencias, operar, rastrear, reportes y ayuda. Todo se maneja con
// teclado y raton. La CLI queda como herramienta de pruebas.
// -----------------------------------------------------------------------------

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gui_model.hpp"

namespace {

using nodedispatch::AgencyRow;
using nodedispatch::ClientRow;
using nodedispatch::GuiAction;
using nodedispatch::GuiModel;
using nodedispatch::HistoryRow;
using nodedispatch::PackageRow;

// El modelo devuelve Designar::DynArray (regla del núcleo). La capa SFML usa
// std::vector internamente; esta copia convierte entre ambos.
template <typename T>
std::vector<T> toVector(const Designar::DynArray<T>& source)
{
    std::vector<T> out;
    out.reserve(source.size());
    for (std::size_t i = 0; i < source.size(); ++i)
    {
        out.push_back(source[i]);
    }
    return out;
}

const sf::Color kBackground(26, 28, 38);
const sf::Color kPanel(40, 44, 58);
const sf::Color kPanelAlt(48, 53, 70);
const sf::Color kBorder(88, 96, 120);
const sf::Color kAccent(70, 130, 210);
const sf::Color kText(226, 228, 236);
const sf::Color kMuted(150, 156, 172);
const sf::Color kError(220, 90, 90);
const sf::Color kSuccess(90, 205, 130);

constexpr float kWindowW = 1280.f;
constexpr float kWindowH = 800.f;

enum class Screen {
    Register,
    Clients,
    Agencies,
    Operate,
    Track,
    Reports,
    Help
};

enum Action {
    A_NONE = 0,
    A_REG_GENERATE,
    A_REG_SUBMIT,
    A_CLI_SAVE,
    A_CLI_NEW,
    A_AG_CREATE,
    A_AG_RENAME,
    A_OP_SCAN,
    A_OP_DISPATCH,
    A_OP_OUT,
    A_OP_DELIVER,
    A_OP_RETURN,
    A_OP_CANCEL,
    A_OP_PAID,
    A_TRACK_GO,
    A_RESET,
    A_SELECT_CLIENT = 100,
    A_SELECT_AGENCY = 200,
    A_SELECT_PACKAGE = 300
};

struct Field {
    std::string label;
    std::string value;
    std::string hint;
    float x = 0.f;
    float y = 0.f;
    float w = 0.f;
    float h = 0.f;
    bool active = false;
};

struct Button {
    float x, y, w, h;
    const char* label;
    int action;
};

struct Ui {
    Screen screen = Screen::Register;
    std::vector<Field> reg, cli, ag, op, tr;
    int active = 0;
    std::string regMsg, cliMsg, agMsg, opMsg, trMsg;
    std::vector<HistoryRow> trackRows;
    std::string trackSummary;
};

// --- Helpers de texto y entrada ---------------------------------------------

bool parseCents(const std::string& text, std::int64_t& out)
{
    if (text.empty() || text.size() > 15)
    {
        return false;
    }
    std::int64_t value = 0;
    for (char c : text)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

// Acepta "1", "1.5" y "1,5". Rechaza negativos y basura.
bool parseWeight(const std::string& text, double& out)
{
    if (text.empty() || text.size() > 12)
    {
        return false;
    }

    bool dot = false;
    for (char c : text)
    {
        if (c == '.' || c == ',')
        {
            if (dot)
            {
                return false;
            }
            dot = true;
        }
        else if (c < '0' || c > '9')
        {
            return false;
        }
    }

    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), ',', '.');
    std::istringstream in(normalized);
    in >> out;
    return !in.fail() && out > 0.0;
}

void drawText(sf::RenderWindow& window, const sf::Font* font,
              const std::string& value, unsigned size, float x, float y,
              sf::Color color, bool centered = false)
{
    if (font == nullptr)
    {
        return;
    }
    sf::Text text;
    text.setFont(*font);
    // Los textos del proyecto son UTF-8 ("·", "á"); fromUtf8 evita que cada
    // byte acentuado se dibuje como un glifo suelto.
    text.setString(sf::String::fromUtf8(value.begin(), value.end()));
    text.setCharacterSize(size);
    text.setFillColor(color);
    if (centered)
    {
        const sf::FloatRect bounds = text.getLocalBounds();
        text.setOrigin(bounds.left + bounds.width / 2.f,
                       bounds.top + bounds.height / 2.f);
    }
    text.setPosition(x, y);
    window.draw(text);
}

void drawPanel(sf::RenderWindow& window, const sf::Font* font, float x, float y,
               float w, float h, const std::string& title,
               const std::string& body, sf::Color bodyColor = kMuted)
{
    sf::RectangleShape box(sf::Vector2f(w, h));
    box.setPosition(x, y);
    box.setFillColor(kPanel);
    box.setOutlineColor(kBorder);
    box.setOutlineThickness(1.f);
    window.draw(box);
    drawText(window, font, title, 15, x + 16.f, y + 12.f, kText);

    const std::size_t maxChars = static_cast<std::size_t>((w - 32.f) / 7.5f);
    float ty = y + 38.f;
    const float bottom = y + h - 10.f;

    // Una "linea" del cuerpo se refluye por palabras y conserva su sangria
    // inicial: asi el arbol de agencias (depth * 2 espacios) se ve como arbol.
    const auto drawWrapped = [&](const std::string& raw, float& lineY) {
        std::size_t indent = 0;
        while (indent < raw.size() && raw[indent] == ' ')
        {
            ++indent;
        }
        const std::string prefix = raw.substr(0, indent);

        std::istringstream words(raw);
        std::string word;
        std::string line;
        while (words >> word && lineY < bottom)
        {
            if (!line.empty() && line.size() + 1 + word.size() > maxChars)
            {
                drawText(window, font, prefix + line, 13, x + 16.f, lineY,
                         bodyColor);
                lineY += 19.f;
                line.clear();
            }
            if (!line.empty())
            {
                line += ' ';
            }
            line += word;
        }
        if (!line.empty() && lineY < bottom)
        {
            drawText(window, font, prefix + line, 13, x + 16.f, lineY, bodyColor);
            lineY += 19.f;
        }
    };

    std::size_t start = 0;
    while (start <= body.size() && ty < bottom)
    {
        const std::size_t nl = body.find('\n', start);
        const std::string raw =
            body.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        if (raw.find_first_not_of(' ') == std::string::npos)
        {
            ty += 19.f; // linea en blanco: separa parrafos
        }
        else
        {
            drawWrapped(raw, ty);
        }
        if (nl == std::string::npos)
        {
            break;
        }
        start = nl + 1;
    }
}

void drawListPanel(sf::RenderWindow& window, const sf::Font* font, float x,
                   float y, float w, float h, const std::string& title,
                   const std::vector<std::string>& rows,
                   sf::Color color = kText)
{
    sf::RectangleShape box(sf::Vector2f(w, h));
    box.setPosition(x, y);
    box.setFillColor(kPanel);
    box.setOutlineColor(kBorder);
    box.setOutlineThickness(1.f);
    window.draw(box);
    drawText(window, font, title, 15, x + 16.f, y + 12.f, kText);

    float ty = y + 38.f;
    for (const std::string& row : rows)
    {
        if (ty > y + h - 14.f)
        {
            break;
        }
        drawText(window, font, row, 13, x + 16.f, ty, color);
        ty += 20.f;
    }
}

void drawField(sf::RenderWindow& window, const sf::Font* font, const Field& f)
{
    sf::RectangleShape box(sf::Vector2f(f.w, f.h));
    box.setPosition(f.x, f.y);
    box.setFillColor(f.active ? sf::Color(60, 70, 95) : kPanel);
    box.setOutlineColor(f.active ? kAccent : kBorder);
    box.setOutlineThickness(f.active ? 2.f : 1.f);
    window.draw(box);

    drawText(window, font, f.label, 12, f.x + 10.f, f.y + 3.f, kMuted);

    const std::string shown =
        f.value.empty() ? f.hint : f.value + (f.active ? "_" : "");
    drawText(window, font, shown, 16, f.x + 10.f, f.y + 18.f,
             f.value.empty() ? sf::Color(110, 116, 132) : kText);
}

void drawButton(sf::RenderWindow& window, const sf::Font* font,
                const Button& b, bool hovered)
{
    sf::RectangleShape box(sf::Vector2f(b.w, b.h));
    box.setPosition(b.x, b.y);
    box.setFillColor(hovered ? sf::Color(84, 144, 224) : kPanelAlt);
    box.setOutlineColor(hovered ? sf::Color(150, 200, 255) : kBorder);
    box.setOutlineThickness(1.f);
    window.draw(box);
    drawText(window, font, b.label, 14, b.x + b.w / 2.f, b.y + b.h / 2.f,
             kText, true);
}

bool contains(const Button& b, float mx, float my)
{
    return mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h;
}

// Columnas de una tabla: ancho y desplazamiento acumulado.
struct Column {
    const char* title;
    float width;
};

void drawTableHeader(sf::RenderWindow& window, const sf::Font* font, float x,
                     float y, const std::vector<Column>& columns)
{
    float cx = x;
    for (const Column& column : columns)
    {
        drawText(window, font, column.title, 12, cx, y, kMuted);
        cx += column.width;
    }
    sf::RectangleShape line(sf::Vector2f(cx - x, 1.f));
    line.setPosition(x, y + 18.f);
    line.setFillColor(kBorder);
    window.draw(line);
}

void drawTableRow(sf::RenderWindow& window, const sf::Font* font, float x,
                  float y, const std::vector<Column>& columns,
                  const std::vector<std::string>& cells, bool selected)
{
    float total = 0.f;
    for (const Column& column : columns)
    {
        total += column.width;
    }

    if (selected)
    {
        sf::RectangleShape highlight(sf::Vector2f(total, 24.f));
        highlight.setPosition(x - 4.f, y - 3.f);
        highlight.setFillColor(sf::Color(58, 76, 108));
        window.draw(highlight);
    }

    float cx = x;
    for (std::size_t i = 0; i < columns.size() && i < cells.size(); ++i)
    {
        drawText(window, font, cells[i], 13, cx, y, kText);
        cx += columns[i].width;
    }
}

sf::Color messageColor(const std::string& message)
{
    return message.rfind("ERROR", 0) == 0 ? kError : kSuccess;
}

// --- Estado de la interfaz ---------------------------------------------------

std::vector<Field>* formFor(Ui& ui)
{
    switch (ui.screen)
    {
    case Screen::Register:
        return &ui.reg;
    case Screen::Clients:
        return &ui.cli;
    case Screen::Agencies:
        return &ui.ag;
    case Screen::Operate:
        return &ui.op;
    case Screen::Track:
        return &ui.tr;
    case Screen::Reports:
    case Screen::Help:
        break;
    }
    return nullptr;
}

void focusField(Ui& ui, int index)
{
    std::vector<Field>* form = formFor(ui);
    if (form == nullptr || form->empty())
    {
        return;
    }
    for (Field& field : *form)
    {
        field.active = false;
    }
    ui.active = (index % static_cast<int>(form->size()) + static_cast<int>(form->size())) %
                static_cast<int>(form->size());
    (*form)[static_cast<std::size_t>(ui.active)].active = true;
}

Field makeField(const char* label, const char* hint, float x, float y, float w,
                float h)
{
    Field field;
    field.label = label;
    field.hint = hint;
    field.x = x;
    field.y = y;
    field.w = w;
    field.h = h;
    return field;
}

std::vector<Button> buttonsFor(Screen screen)
{
    switch (screen)
    {
    case Screen::Register:
        return {{24.f, 556.f, 215.f, 40.f, "Generar codigo", A_REG_GENERATE},
                {249.f, 556.f, 215.f, 40.f, "Registrar paquete", A_REG_SUBMIT}};

    case Screen::Clients:
        return {{24.f, 348.f, 215.f, 38.f, "Nuevo", A_CLI_NEW},
                {249.f, 348.f, 215.f, 38.f, "Guardar cambios", A_CLI_SAVE}};

    case Screen::Agencies:
        return {{24.f, 250.f, 215.f, 38.f, "Crear", A_AG_CREATE},
                {249.f, 250.f, 215.f, 38.f, "Renombrar", A_AG_RENAME}};

    case Screen::Operate:
        return {{24.f, 206.f, 215.f, 36.f, "Escanear", A_OP_SCAN},
                {249.f, 206.f, 215.f, 36.f, "Despachar", A_OP_DISPATCH},
                {24.f, 248.f, 215.f, 36.f, "A reparto", A_OP_OUT},
                {249.f, 248.f, 215.f, 36.f, "Entregar", A_OP_DELIVER},
                {24.f, 290.f, 215.f, 36.f, "Devolver", A_OP_RETURN},
                {249.f, 290.f, 215.f, 36.f, "Cancelar", A_OP_CANCEL},
                {24.f, 332.f, 215.f, 36.f, "Marcar pagado", A_OP_PAID}};

    case Screen::Track:
        return {{24.f, 150.f, 215.f, 38.f, "Rastrear", A_TRACK_GO}};

    case Screen::Help:
        return {{24.f, 660.f, 240.f, 40.f, "Reiniciar demo", A_RESET}};

    case Screen::Reports:
        break;
    }
    return {};
}

// --- Dibujo por pantalla -----------------------------------------------------

const std::vector<Column> kClientColumns = {{"Cedula", 100.f},
                                            {"Nombre", 210.f},
                                            {"Telefono", 120.f},
                                            {"Direccion", 300.f}};

const std::vector<Column> kAgencyColumns = {{"ID", 110.f},
                                            {"Nombre", 210.f},
                                            {"Padre", 110.f}};

const std::vector<Column> kPackageColumns = {{"Codigo", 150.f},
                                             {"Estado", 110.f},
                                             {"Pago", 120.f},
                                             {"Agencia", 110.f},
                                             {"Total", 100.f}};

const std::vector<Column> kHistoryColumns = {{"Fecha", 120.f},
                                             {"Estado", 110.f},
                                             {"Sede", 100.f},
                                             {"Nota", 400.f}};

void drawRegister(sf::RenderWindow& window, const sf::Font* font, const Ui& ui)
{
    for (const Field& field : ui.reg)
    {
        drawField(window, font, field);
    }
    if (!ui.regMsg.empty())
    {
        drawPanel(window, font, 24.f, 606.f, 440.f, 80.f, "Resultado", ui.regMsg,
                  messageColor(ui.regMsg));
    }

    drawPanel(window, font, 496.f, 96.f, 760.f, 590.f, "Como registrar",
              "1. Escribe o genera el codigo de rastreo. 2. Elige la agencia "
              "destino de la lista de agencias. 3. Escribe las cedulas del "
              "remitente y del destinatario; deben existir en Clientes. 4. "
              "Completa peso (kg), importe en centavos, pago (1 = cobro destino, "
              "0 = prepago), entrega (1 = domicilio, 0 = agencia) y nivel (1 "
              "EXPRESS, 2 PRIORIDAD, 3 ESTANDAR). El paquete nace REGISTRADO: "
              "escanéalo en Operar para ponerlo en transito y en la agencia "
              "destino para poder despacharlo.  El recargo de ultima milla es "
              "de 300 centavos y solo se cobra a domicilio.");
}

void drawClients(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                 const std::vector<ClientRow>& rows)
{
    for (const Field& field : ui.cli)
    {
        drawField(window, font, field);
    }
    if (!ui.cliMsg.empty())
    {
        drawPanel(window, font, 24.f, 400.f, 440.f, 90.f, "Resultado", ui.cliMsg,
                  messageColor(ui.cliMsg));
    }

    drawTableHeader(window, font, 500.f, 96.f, kClientColumns);
    float y = 124.f;
    int shown = 0;
    for (std::size_t i = 0; i < rows.size() && shown < 20; ++i, ++shown)
    {
        drawTableRow(window, font, 500.f, y, kClientColumns,
                     {rows[i].nationalId, rows[i].firstName + " " + rows[i].lastName,
                      rows[i].phone, rows[i].address},
                     false);
        y += 26.f;
    }
    if (rows.empty())
    {
        drawText(window, font, "Sin clientes registrados", 14, 500.f, y, kMuted);
    }
}

void drawAgencies(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                  const std::vector<AgencyRow>& rows, const std::string& tree)
{
    for (const Field& field : ui.ag)
    {
        drawField(window, font, field);
    }
    if (!ui.agMsg.empty())
    {
        drawPanel(window, font, 24.f, 300.f, 440.f, 90.f, "Resultado", ui.agMsg,
                  messageColor(ui.agMsg));
    }

    drawTableHeader(window, font, 500.f, 96.f, kAgencyColumns);
    float y = 124.f;
    for (const AgencyRow& row : rows)
    {
        drawTableRow(window, font, 500.f, y, kAgencyColumns,
                     {row.id, row.name, row.parentId.empty() ? "-" : row.parentId},
                     false);
        y += 26.f;
    }

    drawPanel(window, font, 500.f, y + 20.f, 500.f, 300.f, "Arbol", tree);
}

void drawOperate(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                 const std::vector<PackageRow>& rows)
{
    for (const Field& field : ui.op)
    {
        drawField(window, font, field);
    }
    if (!ui.opMsg.empty())
    {
        drawPanel(window, font, 24.f, 386.f, 440.f, 100.f, "Resultado", ui.opMsg,
                  messageColor(ui.opMsg));
    }

    drawTableHeader(window, font, 500.f, 96.f, kPackageColumns);
    float y = 124.f;
    int shown = 0;
    for (const PackageRow& row : rows)
    {
        if (shown >= 20)
        {
            break;
        }
        drawTableRow(window, font, 500.f, y, kPackageColumns,
                     {row.code, row.status, row.payment, row.agency, row.total},
                     false);
        y += 26.f;
        ++shown;
    }
    if (rows.size() > 20)
    {
        drawText(window, font, "... y " + std::to_string(rows.size() - 20) + " mas",
                 12, 500.f, y, kMuted);
    }
    if (rows.empty())
    {
        drawText(window, font, "Sin paquetes", 14, 500.f, y, kMuted);
    }
}

void drawTrack(sf::RenderWindow& window, const sf::Font* font, const Ui& ui)
{
    for (const Field& field : ui.tr)
    {
        drawField(window, font, field);
    }
    if (!ui.trackSummary.empty())
    {
        drawPanel(window, font, 24.f, 205.f, 440.f, 150.f, "Estado actual",
                  ui.trackSummary, kText);
    }

    drawTableHeader(window, font, 500.f, 96.f, kHistoryColumns);
    float y = 124.f;
    for (const HistoryRow& row : ui.trackRows)
    {
        drawTableRow(window, font, 500.f, y, kHistoryColumns,
                     {row.when, row.status, row.agency, row.note}, false);
        y += 26.f;
    }
    if (ui.trackRows.empty())
    {
        drawText(window, font, "Escribe un codigo y pulsa Rastrear", 14, 500.f, y,
                 kMuted);
    }
}

void drawReports(sf::RenderWindow& window, const sf::Font* font,
                 const GuiModel& model)
{
    drawListPanel(window, font, 24.f, 96.f, 400.f, 90.f, "Ingresos cobrados",
                  {model.revenue()}, kSuccess);

    drawListPanel(window, font, 24.f, 200.f, 400.f, 240.f,
                  "Paquetes por estado", toVector(model.statusCounts()));

    drawListPanel(window, font, 448.f, 96.f, 808.f, 344.f, "Totales por agencia",
                  toVector(model.agencyTotals()));
}

void drawHelp(sf::RenderWindow& window, const sf::Font* font)
{
    drawPanel(window, font, 24.f, 96.f, 760.f, 540.f, "Guion de la demo",
              "1. F2 Clientes: muestra los tres clientes de la semilla y crea uno "
              "nuevo (por ejemplo V-4 / Pedro / Diaz). 2. F3 Agencias: mira el "
              "arbol y renombra una sede. 3. F1 Registrar: genera un codigo, elige "
              "AG-CCS-CH, usa V-1 y V-4, peso 1.5, importe 1500, prepago, retiro "
              "en agencia, nivel EXPRESS. 4. F4 Operar: selecciona el paquete en "
              "la lista y pulsa Escanear con AG-CCS para sacarlo de la sede. "
              "5. Escanea otra vez con AG-CCS-CH: llego a destino. 6. Pulsa "
              "Despachar: el EXPRESS prepago se entrega. 7. Repite con el paquete "
              "de cobro destino: Despachar lo deja en reparto y Entregar falla "
              "hasta que pulses Marcar pagado. 8. F5 Rastrear: mira la linea de "
              "tiempo con la sede de cada evento. 9. F6 Reportes: ingresos y "
              "totales por agencia.  Todo se guarda solo en nodedispatch.dat.");

    drawPanel(window, font, 808.f, 96.f, 448.f, 540.f, "Controles",
              "F1 Registrar | F2 Clientes | F3 Agencias | F4 Operar | F5 Rastrear "
              "| F6 Reportes | F7 Ayuda.  Tab: siguiente campo.  Enter: accion "
              "principal de la pantalla.  Esc: salir guardando.  Raton: clic en "
              "pestanas, campos, botones y filas.  Las agencias no se borran y no se mueven "
              "de padre: solo se crean y se renombran.  La cedula de un cliente es "
              "su clave y no cambia: los demas datos si se editan.");
}

// Orden, ancho y origen de las pestanas. Lo usan el dibujo y el clic para que
// una pestana se vea donde se puede pulsar.
const Screen kTabScreens[7] = {Screen::Register, Screen::Clients,
                               Screen::Agencies, Screen::Operate,
                               Screen::Track,    Screen::Reports,
                               Screen::Help};
const float kTabFirstX = 20.f;
const float kTabStep = 174.f;
const float kTabWidth = 168.f;
const float kTabY = 16.f;
const float kTabHeight = 40.f;

void drawTabBar(sf::RenderWindow& window, const sf::Font* font, Screen active)
{
    const char* labels[7] = {"F1 Registrar", "F2 Clientes", "F3 Agencias",
                             "F4 Operar",     "F5 Rastrear", "F6 Reportes",
                             "F7 Ayuda"};

    for (int i = 0; i < 7; ++i)
    {
        const float x = kTabFirstX + static_cast<float>(i) * kTabStep;
        const bool isActive = kTabScreens[i] == active;

        sf::RectangleShape tab(sf::Vector2f(kTabWidth, kTabHeight));
        tab.setPosition(x, kTabY);
        tab.setFillColor(isActive ? kAccent : kPanel);
        tab.setOutlineColor(kBorder);
        tab.setOutlineThickness(1.f);
        window.draw(tab);

        drawText(window, font, labels[i], 14, x + 84.f, 36.f,
                 isActive ? sf::Color::White : kMuted, true);
    }
}

// --- Acciones ----------------------------------------------------------------

void submitRegister(Ui& ui, GuiModel& model)
{
    std::int64_t baseCents = 0;
    double weight = 0.0;

    if (!parseCents(ui.reg[5].value, baseCents))
    {
        ui.regMsg = "ERROR: importe invalido (solo digitos, en centavos)";
        return;
    }
    if (!parseWeight(ui.reg[4].value, weight))
    {
        ui.regMsg = "ERROR: peso invalido (ejemplo 1.5)";
        return;
    }

    int level = 1;
    if (!ui.reg[8].value.empty())
    {
        std::int64_t parsed = 0;
        if (!parseCents(ui.reg[8].value, parsed) || parsed < 1 || parsed > 3)
        {
            ui.regMsg = "ERROR: nivel invalido (1, 2 o 3)";
            return;
        }
        level = static_cast<int>(parsed);
    }

    ui.regMsg = model.registerPackage(
        ui.reg[0].value, ui.reg[1].value, ui.reg[2].value, ui.reg[3].value,
        weight, baseCents, ui.reg[6].value == "1", ui.reg[7].value == "1",
        level);

    if (ui.regMsg.rfind("OK", 0) == 0)
    {
        model.save();
        ui.reg[0].value.clear();
        ui.reg[4].value.clear();
        ui.reg[5].value.clear();
        focusField(ui, 1);
    }
}

void handleAction(int action, Ui& ui, GuiModel& model)
{
    const std::string code = ui.op[0].value;
    const std::string agency = ui.op[1].value;

    if (action >= A_SELECT_CLIENT && action < A_SELECT_AGENCY)
    {
        const int index = action - A_SELECT_CLIENT;
        const std::vector<ClientRow> rows = toVector(model.clients());
        if (index >= 0 && index < static_cast<int>(rows.size()))
        {
            ui.cli[0].value = rows[static_cast<std::size_t>(index)].nationalId;
            ui.cli[1].value = rows[static_cast<std::size_t>(index)].firstName;
            ui.cli[2].value = rows[static_cast<std::size_t>(index)].lastName;
            ui.cli[3].value = rows[static_cast<std::size_t>(index)].phone;
            ui.cli[4].value = rows[static_cast<std::size_t>(index)].address;
            ui.cliMsg.clear();
        }
        return;
    }

    if (action >= A_SELECT_AGENCY && action < A_SELECT_PACKAGE)
    {
        const int index = action - A_SELECT_AGENCY;
        const std::vector<AgencyRow> rows = toVector(model.agencies());
        if (index >= 0 && index < static_cast<int>(rows.size()))
        {
            ui.ag[0].value = rows[static_cast<std::size_t>(index)].id;
            ui.ag[1].value = rows[static_cast<std::size_t>(index)].name;
            ui.ag[2].value = rows[static_cast<std::size_t>(index)].parentId;
            ui.agMsg.clear();
        }
        return;
    }

    if (action >= A_SELECT_PACKAGE)
    {
        const int index = action - A_SELECT_PACKAGE;
        const std::vector<PackageRow> rows = toVector(model.packages());
        if (index >= 0 && index < static_cast<int>(rows.size()))
        {
            ui.op[0].value = rows[static_cast<std::size_t>(index)].code;
            ui.opMsg.clear();
        }
        return;
    }

    switch (action)
    {
    case A_REG_GENERATE:
        ui.reg[0].value = model.generateTrackingCode();
        if (ui.reg[0].value.empty())
        {
            ui.regMsg = "ERROR: no hay codigos libres";
        }
        break;

    case A_REG_SUBMIT:
        submitRegister(ui, model);
        break;

    case A_CLI_NEW:
        for (Field& field : ui.cli)
        {
            field.value.clear();
        }
        focusField(ui, 0);
        ui.cliMsg.clear();
        break;

    case A_CLI_SAVE:
        ui.cliMsg = model.editClient(ui.cli[0].value, ui.cli[1].value,
                                     ui.cli[2].value, ui.cli[3].value,
                                     ui.cli[4].value);
        if (ui.cliMsg.rfind("ERROR", 0) == 0 &&
            ui.cliMsg.find("no existe") != std::string::npos)
        {
            // Guardar sobre una cedula nueva es la forma natural de crearla.
            ui.cliMsg = model.addClient(ui.cli[0].value, ui.cli[1].value,
                                        ui.cli[2].value, ui.cli[3].value,
                                        ui.cli[4].value);
        }
        if (ui.cliMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_AG_CREATE:
        ui.agMsg = model.addAgency(ui.ag[0].value, ui.ag[1].value, ui.ag[2].value);
        if (ui.agMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_AG_RENAME:
        ui.agMsg = model.renameAgency(ui.ag[0].value, ui.ag[1].value);
        if (ui.agMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_SCAN:
        ui.opMsg = model.scan(code, agency);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_DISPATCH:
        ui.opMsg = model.dispatch(agency);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_OUT:
        ui.opMsg = model.operate(code, GuiAction::OUT_FOR_DELIVERY);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_DELIVER:
        ui.opMsg = model.operate(code, GuiAction::DELIVER);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_RETURN:
        ui.opMsg = model.operate(code, GuiAction::RETURN);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_CANCEL:
        ui.opMsg = model.operate(code, GuiAction::CANCEL);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_OP_PAID:
        ui.opMsg = model.operate(code, GuiAction::MARK_PAID);
        if (ui.opMsg.rfind("OK", 0) == 0)
        {
            model.save();
        }
        break;

    case A_TRACK_GO:
        ui.trackSummary = model.track(ui.tr[0].value);
        ui.trackRows = toVector(model.history(ui.tr[0].value));
        break;

    case A_RESET:
        model.resetDemo();
        ui.regMsg.clear();
        ui.cliMsg.clear();
        ui.agMsg.clear();
        ui.opMsg.clear();
        ui.trMsg.clear();
        ui.trackSummary.clear();
        ui.trackRows.clear();
        for (std::vector<Field>* form : {&ui.reg, &ui.cli, &ui.ag, &ui.op, &ui.tr})
        {
            for (Field& field : *form)
            {
                field.value.clear();
            }
        }
        break;

    default:
        break;
    }
}

void primaryAction(Ui& ui, GuiModel& model)
{
    switch (ui.screen)
    {
    case Screen::Register:
        submitRegister(ui, model);
        break;
    case Screen::Clients:
        handleAction(A_CLI_SAVE, ui, model);
        break;
    case Screen::Agencies:
        handleAction(A_AG_CREATE, ui, model);
        break;
    case Screen::Operate:
        handleAction(A_OP_SCAN, ui, model);
        break;
    case Screen::Track:
        handleAction(A_TRACK_GO, ui, model);
        break;
    case Screen::Reports:
    case Screen::Help:
        break;
    }
}

void initUi(Ui& ui)
{
    for (int i = 0; i < 9; ++i)
    {
        float y = 100.f + static_cast<float>(i) * 50.f;
        ui.reg.push_back(makeField("", "", 24.f, y, 440.f, 42.f));
    }
    ui.reg[0].label = "Codigo de rastreo";
    ui.reg[0].hint = "pulsa Generar codigo";
    ui.reg[1].label = "Agencia destino";
    ui.reg[1].hint = "AG-CCS-CH";
    ui.reg[2].label = "Cedula del remitente";
    ui.reg[2].hint = "V-1";
    ui.reg[3].label = "Cedula del destinatario";
    ui.reg[3].hint = "V-2";
    ui.reg[4].label = "Peso (kg)";
    ui.reg[4].hint = "1.5";
    ui.reg[5].label = "Importe base (centavos)";
    ui.reg[5].hint = "1500";
    ui.reg[6].label = "Pago (1 = cobro destino, 0 = prepago)";
    ui.reg[6].hint = "0";
    ui.reg[7].label = "Entrega (1 = domicilio, 0 = agencia)";
    ui.reg[7].hint = "0";
    ui.reg[8].label = "Nivel (1 EXPRESS, 2 PRIORIDAD, 3 ESTANDAR)";
    ui.reg[8].hint = "1";

    const char* clientLabels[5] = {"Cedula", "Nombre", "Apellido", "Telefono",
                                   "Direccion"};
    for (int i = 0; i < 5; ++i)
    {
        float y = 100.f + static_cast<float>(i) * 48.f;
        ui.cli.push_back(makeField(clientLabels[i], "", 24.f, y, 440.f, 40.f));
    }

    const char* agencyLabels[3] = {"ID de la agencia", "Nombre", "ID del padre"};
    const char* agencyHints[3] = {"AG-NUEVA", "Nombre visible",
                                  "vacio = agencia raiz"};
    for (int i = 0; i < 3; ++i)
    {
        float y = 100.f + static_cast<float>(i) * 48.f;
        ui.ag.push_back(
            makeField(agencyLabels[i], agencyHints[i], 24.f, y, 440.f, 40.f));
    }

    ui.op.push_back(makeField("Codigo del paquete", "selecciona o escribe", 24.f,
                              100.f, 440.f, 40.f));
    ui.op.push_back(makeField("Agencia", "AG-CCS-CH", 24.f, 148.f, 440.f, 40.f));

    ui.tr.push_back(
        makeField("Codigo de rastreo", "ND-2026000001", 24.f, 100.f, 440.f, 40.f));

    focusField(ui, 0);
}

} // namespace

int main(int argc, char** argv)
{
    GuiModel model;
    model.load(); // si hay nodedispatch.dat, continua la sesion anterior

    sf::RenderWindow window(sf::VideoMode(1280, 800),
                            "NodeDispatch - logistica en memoria");
    window.setFramerateLimit(60);

    // La fuente se busca junto al ejecutable y, si no, en el sistema.
    const std::string executable = argc > 0 ? argv[0] : "";
    const std::size_t slash = executable.find_last_of('/');
    const std::string directory =
        slash == std::string::npos ? std::string() : executable.substr(0, slash + 1);

    sf::Font font;
    bool hasFont = font.loadFromFile(directory + "assets/DejaVuSans.ttf");
    if (!hasFont)
    {
        hasFont = font.loadFromFile("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    }
    if (!hasFont)
    {
        hasFont = font.loadFromFile(
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    }
    if (!hasFont)
    {
        std::cerr << "Aviso: sin fuente TTF; el texto no se dibujara.\n";
    }
    const sf::Font* fontPtr = hasFont ? &font : nullptr;

    Ui ui;
    initUi(ui);

    while (window.isOpen())
    {
        sf::Event event;
        while (window.pollEvent(event))
        {
            if (event.type == sf::Event::Closed)
            {
                model.save();
                window.close();
            }

            if (event.type == sf::Event::KeyPressed)
            {
                switch (event.key.code)
                {
                case sf::Keyboard::Escape:
                    model.save();
                    window.close();
                    break;
                case sf::Keyboard::F1:
                    ui.screen = Screen::Register;
                    focusField(ui, 0);
                    break;
                case sf::Keyboard::F2:
                    ui.screen = Screen::Clients;
                    focusField(ui, 0);
                    break;
                case sf::Keyboard::F3:
                    ui.screen = Screen::Agencies;
                    focusField(ui, 0);
                    break;
                case sf::Keyboard::F4:
                    ui.screen = Screen::Operate;
                    focusField(ui, 0);
                    break;
                case sf::Keyboard::F5:
                    ui.screen = Screen::Track;
                    focusField(ui, 0);
                    break;
                case sf::Keyboard::F6:
                    ui.screen = Screen::Reports;
                    break;
                case sf::Keyboard::F7:
                    ui.screen = Screen::Help;
                    break;
                case sf::Keyboard::Tab:
                    focusField(ui, ui.active + 1);
                    break;
                case sf::Keyboard::Enter:
                    primaryAction(ui, model);
                    break;
                case sf::Keyboard::BackSpace:
                {
                    std::vector<Field>* form = formFor(ui);
                    if (form != nullptr && !form->empty())
                    {
                        Field& field =
                            (*form)[static_cast<std::size_t>(ui.active)];
                        if (!field.value.empty())
                        {
                            field.value.pop_back();
                        }
                    }
                    break;
                }
                default:
                    break;
                }
            }

            if (event.type == sf::Event::TextEntered)
            {
                const char c = static_cast<char>(event.text.unicode);
                if (c >= 32 && c < 127)
                {
                    std::vector<Field>* form = formFor(ui);
                    if (form != nullptr && !form->empty())
                    {
                        (*form)[static_cast<std::size_t>(ui.active)].value += c;
                    }
                }
            }

            if (event.type == sf::Event::MouseButtonPressed &&
                event.mouseButton.button == sf::Mouse::Left)
            {
                const float mx = static_cast<float>(event.mouseButton.x);
                const float my = static_cast<float>(event.mouseButton.y);

                // Pestanas: mismo rectangulo que dibuja drawTabBar.
                for (int i = 0; i < 7; ++i)
                {
                    const float tx = kTabFirstX + static_cast<float>(i) * kTabStep;
                    if (mx >= tx && mx <= tx + kTabWidth && my >= kTabY &&
                        my <= kTabY + kTabHeight)
                    {
                        ui.screen = kTabScreens[i];
                        focusField(ui, 0);
                        break;
                    }
                }

                for (const Button& button : buttonsFor(ui.screen))
                {
                    if (contains(button, mx, my))
                    {
                        handleAction(button.action, ui, model);
                    }
                }

                std::vector<Field>* form = formFor(ui);
                if (form != nullptr)
                {
                    for (std::size_t i = 0; i < form->size(); ++i)
                    {
                        const Field& field = (*form)[i];
                        if (mx >= field.x && mx <= field.x + field.w &&
                            my >= field.y && my <= field.y + field.h)
                        {
                            focusField(ui, static_cast<int>(i));
                            break;
                        }
                    }
                }

                // Filas de las tablas (de arriba abajo, en el mismo orden que
                // las dibuja cada pantalla).
                const float rowTop = 124.f;
                const float rowHeight = 26.f;
                if (mx >= 496.f && mx <= 1256.f && my >= rowTop)
                {
                    const int index =
                        static_cast<int>((my - rowTop) / rowHeight);

                    if (ui.screen == Screen::Clients)
                    {
                        const int total = static_cast<int>(model.clients().size());
                        if (index >= 0 && index < total)
                        {
                            handleAction(A_SELECT_CLIENT + index, ui, model);
                        }
                    }
                    else if (ui.screen == Screen::Agencies)
                    {
                        const int total = static_cast<int>(model.agencies().size());
                        if (index >= 0 && index < total)
                        {
                            handleAction(A_SELECT_AGENCY + index, ui, model);
                        }
                    }
                    else if (ui.screen == Screen::Operate)
                    {
                        const int total = static_cast<int>(model.packages().size());
                        if (index >= 0 && index < total && index < 20)
                        {
                            handleAction(A_SELECT_PACKAGE + index, ui, model);
                        }
                    }
                }
            }
        }

        window.clear(kBackground);

        drawTabBar(window, fontPtr, ui.screen);
        drawText(window, fontPtr, "NodeDispatch", 22, 20.f, 64.f, kText);
        drawText(window, fontPtr,
                 "Logistica en memoria · datos de demostracion · Guardado automatico",
                 13, 220.f, 70.f, kMuted);

        const sf::Vector2i mouse = sf::Mouse::getPosition(window);
        const float mx = static_cast<float>(mouse.x);
        const float my = static_cast<float>(mouse.y);

        switch (ui.screen)
        {
        case Screen::Register:
            drawRegister(window, fontPtr, ui);
            break;
        case Screen::Clients:
            drawClients(window, fontPtr, ui, toVector(model.clients()));
            break;
        case Screen::Agencies:
            drawAgencies(window, fontPtr, ui, toVector(model.agencies()), model.agencyTree());
            break;
        case Screen::Operate:
            drawOperate(window, fontPtr, ui, toVector(model.packages()));
            break;
        case Screen::Track:
            drawTrack(window, fontPtr, ui);
            break;
        case Screen::Reports:
            drawReports(window, fontPtr, model);
            break;
        case Screen::Help:
            drawHelp(window, fontPtr);
            break;
        }

        // Botones al final para que el hover use la posicion actual del raton.
        for (const Button& button : buttonsFor(ui.screen))
        {
            drawButton(window, fontPtr, button, contains(button, mx, my));
        }

        window.display();
    }

    return 0;
}
