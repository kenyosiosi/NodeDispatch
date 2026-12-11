// -----------------------------------------------------------------------------
// NodeDispatch - Interfaz grafica (SFML 2.6)
//
// Ocho pantallas conectadas a la fachada a traves de GuiModel: registrar,
// clientes, agencias, operar, rastrear, reportes, ayuda y la demo animada de
// la B4. Todo se maneja con teclado y raton. La CLI queda como herramienta de
// pruebas.
// -----------------------------------------------------------------------------

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "gui_model.hpp"
#include "nodedispatch/node_dispatch.hpp"
#include <array.hpp>  // Designar::DynArray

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

// ============================================================================
// TEMA VISUAL INDUSTRIAL (Consola logística alto contraste)
// ============================================================================
struct Theme {
    // Paleta semántica
    sf::Color bg_canvas      = {18, 20, 23};      // #121417
    sf::Color bg_panel       = {26, 30, 36};      // #1A1E24
    sf::Color bg_input       = {13, 15, 18};      // #0D0F12
    sf::Color accent_focus   = {230, 126, 34};    // #E67E22 (naranja industrial)
    sf::Color accent_primary = {37, 99, 235};     // #2563EB
    sf::Color status_ok      = {22, 163, 74};     // #16A34A
    sf::Color status_warn    = {217, 119, 6};     // #D97706
    sf::Color status_danger  = {220, 38, 38};     // #DC2626
    sf::Color text_primary   = {243, 244, 246};   // #F3F4F6
    sf::Color text_muted     = {156, 163, 175};   // #9CA3AF
    sf::Color border_subtle  = {43, 48, 58};      // #2B303A

    // Tipografía
    unsigned sz_title = 20;
    unsigned sz_h1    = 16;
    unsigned sz_body  = 13;
    unsigned sz_small = 11;
    unsigned sz_mono  = 12;

    // Espaciado / radios
    float radius_sm = 3.f;
    float radius_md = 5.f;
    float gap       = 8.f;
    float pad       = 12.f;
};

inline Theme g_theme; // instancia global

constexpr float kWindowW = 1280.f;
constexpr float kWindowH = 800.f;

// Tablas: la misma caja sirve para dibujar las filas y para clicarlas.
constexpr float kTableX = 500.f;
constexpr float kTableRowTop = 148.f;
constexpr float kTableRowH = 26.f;

// Panel de controles de la demo (F8): dibujo y clic comparten coordenadas.
constexpr float kDemoTop = 96.f;
constexpr float kDemoPanelX = 16.f;
constexpr float kDemoPanelW = 280.f;
constexpr float kDemoPlayY = 148.f;
constexpr float kDemoStepY = 192.f;
constexpr float kDemoSliderX = 24.f;
constexpr float kDemoSliderY = 260.f;
constexpr float kDemoSliderW = 248.f;
constexpr float kDemoFilterY = 312.f;
constexpr float kDemoFilterStep = 26.f;
constexpr float kDemoLoadY = 440.f;

enum class Screen {
    Register,
    Clients,
    Agencies,
    Operate,
    Track,
    Reports,
    Help,
    Demo        // F8 - Animación árbol + despacho (B4)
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
    A_DEMO_PLAY,
    A_DEMO_STEP,
    A_DEMO_LOAD,
    A_DEMO_RESET,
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

    // Demo / Animación (B4)
    bool demoPlaying = true;
    float demoTimeScale = 1.f;
    bool demoShowQueue = true;
    bool demoShowInventory = true;
    bool demoShowDelivered = true;
    bool demoShowReturned = true;
    bool demoShowInTransit = true;
    std::string demoSelectedPackage;
    float demoLastTime = 0.f;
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

// ============================================================================
// DIBUJO CON TEMA - Estados: normal / hover / focus / disabled
// ============================================================================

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

// Panel con tema
void drawPanel(sf::RenderWindow& window, const sf::Font* font, float x, float y,
               float w, float h, const std::string& title,
               const std::string& body, sf::Color bodyColor = sf::Color())
{
    const Theme& th = g_theme;
    sf::Color bc = (bodyColor.r == 0 && bodyColor.g == 0 && bodyColor.b == 0) ? th.text_muted : bodyColor;

    sf::RectangleShape box(sf::Vector2f(w, h));
    box.setPosition(x, y);
    box.setFillColor(th.bg_panel);
    box.setOutlineColor(th.border_subtle);
    box.setOutlineThickness(1.f);
    window.draw(box);

    if (!title.empty())
    {
        drawText(window, font, title, th.sz_h1, x + th.pad, y + th.pad / 2.f, th.text_primary);
    }

    if (!body.empty())
    {
        const std::size_t maxChars = static_cast<std::size_t>((w - 2.f * th.pad) / 7.5f);
        float ty = y + th.pad * 2.5f;
        const float bottom = y + h - th.pad;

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
                    drawText(window, font, prefix + line, th.sz_body, x + th.pad, lineY, bc);
                    lineY += th.sz_body + 4.f;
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
                drawText(window, font, prefix + line, th.sz_body, x + th.pad, lineY, bc);
                lineY += th.sz_body + 4.f;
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
                ty += th.sz_body + 4.f;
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
}

// Input field con estados
void drawField(sf::RenderWindow& window, const sf::Font* font, const Field& f,
               bool hovered)
{
    const Theme& th = g_theme;
    bool focused = f.active;

    sf::RectangleShape box(sf::Vector2f(f.w, f.h));
    box.setPosition(f.x, f.y);
    box.setFillColor(th.bg_input);
    box.setOutlineThickness(focused ? 2.f : (hovered ? 1.5f : 1.f));
    box.setOutlineColor(focused ? th.accent_focus : (hovered ? th.accent_primary : th.border_subtle));
    window.draw(box);

    // Label
    drawText(window, font, f.label, th.sz_small, f.x + 8.f, f.y + 2.f, th.text_muted);

    // Valor o hint
    const std::string shown = f.value.empty() ? f.hint : f.value + (focused ? "|" : "");
    sf::Color valColor = f.value.empty() ? th.text_muted : th.text_primary;
    drawText(window, font, shown, th.sz_body, f.x + 10.f, f.y + (f.h - th.sz_body) / 2.f - 1.f, valColor);
}

// Button con variantes: primary, danger, ghost
enum class ButtonVariant { Primary, Danger, Ghost, Secondary };

void drawButton(sf::RenderWindow& window, const sf::Font* font,
                const Button& b, bool hovered, bool disabled,
                ButtonVariant variant = ButtonVariant::Secondary)
{
    const Theme& th = g_theme;
    sf::Color bg, border, text;

    if (disabled)
    {
        bg = sf::Color(th.bg_panel.r, th.bg_panel.g, th.bg_panel.b, 100);
        border = sf::Color(th.border_subtle.r, th.border_subtle.g, th.border_subtle.b, 100);
        text = sf::Color(th.text_muted.r, th.text_muted.g, th.text_muted.b, 100);
    }
    else
    {
        switch (variant)
        {
            case ButtonVariant::Primary:
                bg = hovered ? sf::Color(59, 130, 246) : th.accent_primary; // #3B82F6 hover
                border = th.accent_primary;
                text = sf::Color::White;
                break;
            case ButtonVariant::Danger:
                bg = hovered ? sf::Color(239, 68, 68) : th.status_danger;   // #EF4444 hover
                border = th.status_danger;
                text = sf::Color::White;
                break;
            case ButtonVariant::Ghost:
                bg = hovered ? sf::Color(th.bg_panel.r + 20, th.bg_panel.g + 20, th.bg_panel.b + 20) : th.bg_panel;
                border = hovered ? th.accent_focus : th.border_subtle;
                text = hovered ? th.accent_focus : th.text_primary;
                break;
            default: // Secondary
                bg = hovered ? sf::Color(th.bg_panel.r + 15, th.bg_panel.g + 15, th.bg_panel.b + 15) : th.bg_panel;
                border = hovered ? th.accent_primary : th.border_subtle;
                text = hovered ? th.text_primary : th.text_muted;
                break;
        }
    }

    sf::RectangleShape box(sf::Vector2f(b.w, b.h));
    box.setPosition(b.x, b.y);
    box.setFillColor(bg);
    box.setOutlineColor(border);
    box.setOutlineThickness(1.f);
    window.draw(box);

    drawText(window, font, b.label, th.sz_body, b.x + b.w / 2.f, b.y + b.h / 2.f, text, true);
}

bool contains(const Button& b, float mx, float my)
{
    return mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h;
}

// Jerarquia de botones: primario para la accion que avanza, peligro para la
// salida critica y fantasma para las ayudas.
ButtonVariant variantFor(int action)
{
    switch (action)
    {
    case A_REG_SUBMIT:
    case A_CLI_SAVE:
    case A_AG_CREATE:
    case A_OP_SCAN:
    case A_OP_DELIVER:
    case A_TRACK_GO:
    case A_DEMO_PLAY:
        return ButtonVariant::Primary;

    case A_OP_RETURN:
    case A_OP_CANCEL:
    case A_DEMO_RESET:
        return ButtonVariant::Danger;

    case A_CLI_NEW:
    case A_AG_RENAME:
    case A_OP_PAID:
    case A_DEMO_LOAD:
    case A_DEMO_STEP:
    case A_RESET:
        return ButtonVariant::Ghost;

    default:
        return ButtonVariant::Secondary;
    }
}

// Deshabilitado real: sin codigo no hay nada que operar ni rastrear.
bool actionDisabled(int action, const Ui& ui)
{
    switch (action)
    {
    case A_OP_SCAN:
    case A_OP_DISPATCH:
    case A_OP_OUT:
    case A_OP_DELIVER:
    case A_OP_RETURN:
    case A_OP_CANCEL:
    case A_OP_PAID:
        return ui.op[0].value.empty();

    case A_TRACK_GO:
        return ui.tr[0].value.empty();

    case A_REG_SUBMIT:
        return ui.reg[0].value.empty();

    default:
        return false;
    }
}

// Badge de estado (pill pequeño)
void drawStatusBadge(sf::RenderWindow& window, const sf::Font* font,
                     float x, float y, const std::string& text, sf::Color color)
{
    const Theme& th = g_theme;
    sf::Text tmp;
    tmp.setFont(*font);
    tmp.setString(sf::String::fromUtf8(text.begin(), text.end()));
    tmp.setCharacterSize(th.sz_small);
    sf::FloatRect bounds = tmp.getLocalBounds();

    float padX = 8.f, padY = 3.f;
    float w = bounds.width + 2.f * padX;
    float h = bounds.height + 2.f * padY;

    sf::RectangleShape pill(sf::Vector2f(w, h));
    pill.setPosition(x, y);
    pill.setFillColor(sf::Color(color.r, color.g, color.b, 200));
    window.draw(pill);

    drawText(window, font, text, th.sz_small, x + padX, y + padY - 1.f, sf::Color::White, false);
}

// Columnas de tabla
struct Column {
    const char* title;
    float width;
};

void drawTableHeader(sf::RenderWindow& window, const sf::Font* font, float x,
                     float y, const std::vector<Column>& columns)
{
    const Theme& th = g_theme;
    float cx = x;
    for (const Column& column : columns)
    {
        drawText(window, font, column.title, th.sz_small, cx, y, th.text_muted);
        cx += column.width;
    }
    sf::RectangleShape line(sf::Vector2f(cx - x, 1.f));
    line.setPosition(x, y + th.sz_small + 6.f);
    line.setFillColor(th.border_subtle);
    window.draw(line);
}

void drawTableRow(sf::RenderWindow& window, const sf::Font* font, float x,
                  float y, const std::vector<Column>& columns,
                  const std::vector<std::string>& cells, bool selected,
                  bool hovered, size_t rowIndex,
                  const std::vector<sf::Color>* cellColors = nullptr)
{
    const Theme& th = g_theme;
    float total = 0.f;
    for (const Column& column : columns)
    {
        total += column.width;
    }

    // Fondo zebra / hover / selected
    sf::Color rowBg;
    if (selected)
        rowBg = sf::Color(th.accent_focus.r, th.accent_focus.g, th.accent_focus.b, 40);
    else if (hovered)
        rowBg = sf::Color(th.bg_panel.r + 10, th.bg_panel.g + 10, th.bg_panel.b + 10);
    else if (rowIndex % 2 == 0)
        rowBg = th.bg_panel;
    else
        rowBg = sf::Color(th.bg_panel.r + 4, th.bg_panel.g + 4, th.bg_panel.b + 4);

    sf::RectangleShape rowBgShape(sf::Vector2f(total, 26.f));
    rowBgShape.setPosition(x - 4.f, y - 2.f);
    rowBgShape.setFillColor(rowBg);
    window.draw(rowBgShape);

    // Barra lateral de selección
    if (selected)
    {
        sf::RectangleShape selBar(sf::Vector2f(3.f, 26.f));
        selBar.setPosition(x - 4.f, y - 2.f);
        selBar.setFillColor(th.accent_focus);
        window.draw(selBar);
    }

    float cx = x;
    for (std::size_t i = 0; i < columns.size() && i < cells.size(); ++i)
    {
        const sf::Color cellColor =
            cellColors != nullptr && i < cellColors->size()
                ? (*cellColors)[i]
                : th.text_primary;
        drawText(window, font, cells[i], th.sz_body, cx, y, cellColor);
        cx += columns[i].width;
    }
}

sf::Color messageColor(const std::string& message)
{
    const Theme& th = g_theme;
    return message.rfind("ERROR", 0) == 0 ? th.status_danger : th.status_ok;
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
    case Screen::Demo:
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
    float btnW = 160.f;
    float btnH = 34.f;
    float gap = 12.f;
    float leftX = 24.f;
    float rightX = leftX + btnW + gap;

    switch (screen)
    {
    case Screen::Register:
        return {{leftX, 482.f, 170.f, btnH, "Generar codigo", A_REG_GENERATE},
                {leftX + 182.f, 482.f, 190.f, btnH, "Registrar paquete", A_REG_SUBMIT}};

    case Screen::Clients:
        return {{leftX, 544.f, btnW, btnH, "Nuevo", A_CLI_NEW},
                {rightX, 544.f, btnW, btnH, "Guardar cambios", A_CLI_SAVE}};

    case Screen::Agencies:
        return {{leftX, 444.f, btnW, btnH, "Crear", A_AG_CREATE},
                {rightX, 444.f, btnW, btnH, "Renombrar", A_AG_RENAME}};

    case Screen::Operate:
        return {
            // Grupo flujo
            {leftX, 284.f, btnW, btnH, "Escanear", A_OP_SCAN},
            {rightX, 284.f, btnW, btnH, "Despachar", A_OP_DISPATCH},
            {leftX, 326.f, btnW, btnH, "A reparto", A_OP_OUT},
            {rightX, 326.f, btnW, btnH, "Entregar", A_OP_DELIVER},
            // Grupo financiero / critico
            {leftX, 404.f, btnW, btnH, "Marcar pagado", A_OP_PAID},
            {rightX, 404.f, btnW, btnH, "Devolver", A_OP_RETURN},
            {leftX, 446.f, btnW, btnH, "Cancelar", A_OP_CANCEL},
        };

    case Screen::Track:
        return {{44.f, 190.f, btnW, btnH, "Rastrear", A_TRACK_GO}};

    case Screen::Help:
        return {{leftX, 676.f, 220.f, btnH, "Reiniciar demo", A_RESET}};

    case Screen::Demo:
        // Los controles viven en el panel izquierdo; mismas coordenadas que el
        // dibujo de drawDemo.
        return {
            {kDemoSliderX, kDemoPlayY, kDemoPanelW - 16.f, btnH, "Play / Pause",
             A_DEMO_PLAY},
            {kDemoSliderX, kDemoStepY, kDemoPanelW - 16.f, btnH, "Paso (frame)",
             A_DEMO_STEP},
            {kDemoSliderX, kDemoLoadY, 120.f, btnH, "Carga demo", A_DEMO_LOAD},
            {kDemoSliderX + 128.f, kDemoLoadY, 120.f, btnH, "Limpiar",
             A_DEMO_RESET},
        };

    case Screen::Reports:
        break;
    }
    return {};
}

// --- Componentes reutilizables de las pantallas ------------------------------

void drawSectionLabel(sf::RenderWindow& window, const sf::Font* font, float x,
                      float y, const std::string& text)
{
    const Theme& th = g_theme;
    sf::RectangleShape tick(sf::Vector2f(3.f, 14.f));
    tick.setPosition(x, y + 1.f);
    tick.setFillColor(th.accent_focus);
    window.draw(tick);
    drawText(window, font, text, th.sz_small, x + 10.f, y, th.text_muted);
}

// Tarjeta KPI: etiqueta, valor grande y barra de acento superior.
void drawKpiCard(sf::RenderWindow& window, const sf::Font* font, float x,
                 float y, float w, float h, const std::string& label,
                 const std::string& value, sf::Color accent)
{
    const Theme& th = g_theme;
    sf::RectangleShape card(sf::Vector2f(w, h));
    card.setPosition(x, y);
    card.setFillColor(th.bg_panel);
    card.setOutlineColor(th.border_subtle);
    card.setOutlineThickness(1.f);
    window.draw(card);

    sf::RectangleShape top(sf::Vector2f(w, 3.f));
    top.setPosition(x, y);
    top.setFillColor(accent);
    window.draw(top);

    drawText(window, font, label, th.sz_small, x + 14.f, y + 16.f, th.text_muted);
    drawText(window, font, value, 28, x + 14.f, y + 40.f, th.text_primary);
}

// Barra horizontal de conteo (reportes por estado).
void drawCountBar(sf::RenderWindow& window, const sf::Font* font, float x,
                  float y, float w, const std::string& label, int count,
                  int maxCount, sf::Color color)
{
    const Theme& th = g_theme;
    drawText(window, font, label, th.sz_body, x, y, th.text_primary);
    drawText(window, font, std::to_string(count), th.sz_body, x + w - 24.f, y,
             th.text_muted);

    sf::RectangleShape track(sf::Vector2f(w, 6.f));
    track.setPosition(x, y + 20.f);
    track.setFillColor(th.bg_input);
    window.draw(track);

    if (count > 0 && maxCount > 0)
    {
        const float ratio =
            static_cast<float>(count) / static_cast<float>(maxCount);
        sf::RectangleShape fill(sf::Vector2f(w * ratio, 6.f));
        fill.setPosition(x, y + 20.f);
        fill.setFillColor(color);
        window.draw(fill);
    }
}

// Arbol jerarquico visual (F3): nodos en columna con codos de conexion.
void drawAgencyTree(sf::RenderWindow& window, const sf::Font* font, float x,
                    float y, float w, float h,
                    const std::vector<AgencyRow>& rows)
{
    const Theme& th = g_theme;
    std::unordered_map<std::string, int> index;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        index[rows[i].id] = static_cast<int>(i);
    }

    std::vector<std::vector<int>> children(rows.size());
    std::vector<int> roots;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto parent = index.find(rows[i].parentId);
        if (rows[i].parentId.empty() || parent == index.end())
        {
            roots.push_back(static_cast<int>(i));
        }
        else
        {
            children[static_cast<std::size_t>(parent->second)].push_back(
                static_cast<int>(i));
        }
    }

    const float rowH = 30.f;
    const float indent = 22.f;
    const float maxY = y + h - 18.f;
    float cursorY = y + 4.f;
    int drawn = 0;

    std::function<void(int, int, float)> visit =
        [&](int nodeIndex, int depth, float parentY)
    {
        if (cursorY > maxY)
        {
            return;
        }
        const float rowY = cursorY;
        cursorY += rowH;
        ++drawn;
        const float nodeX = x + 10.f + static_cast<float>(depth) * indent;

        if (parentY > 0.f)
        {
            sf::RectangleShape vline(sf::Vector2f(1.f, rowY - parentY));
            vline.setPosition(nodeX - 8.f, parentY);
            vline.setFillColor(th.border_subtle);
            window.draw(vline);

            sf::RectangleShape hline(sf::Vector2f(8.f, 1.f));
            hline.setPosition(nodeX - 8.f, rowY + 9.f);
            hline.setFillColor(th.border_subtle);
            window.draw(hline);
        }

        sf::RectangleShape marker(sf::Vector2f(8.f, 8.f));
        marker.setPosition(nodeX, rowY + 5.f);
        marker.setFillColor(depth == 0 ? th.accent_focus : th.bg_input);
        marker.setOutlineColor(depth == 0 ? th.accent_focus : th.border_subtle);
        marker.setOutlineThickness(1.f);
        window.draw(marker);

        const AgencyRow& node = rows[static_cast<std::size_t>(nodeIndex)];
        std::string line = node.id;
        if (!node.name.empty())
        {
            line += "  " + node.name;
        }
        const std::size_t maxChars =
            static_cast<std::size_t>((x + w - (nodeX + 16.f)) / 7.0f);
        if (line.size() > maxChars && maxChars > 3)
        {
            line = line.substr(0, maxChars - 2) + "..";
        }
        drawText(window, font, line, th.sz_body, nodeX + 16.f, rowY + 1.f,
                 depth == 0 ? th.text_primary : th.text_muted);

        for (const int child : children[static_cast<std::size_t>(nodeIndex)])
        {
            visit(child, depth + 1, rowY + 9.f);
        }
    };

    for (const int root : roots)
    {
        visit(root, 0, -1.f);
    }

    if (drawn < static_cast<int>(rows.size()))
    {
        drawText(window, font,
                 "+ " + std::to_string(static_cast<int>(rows.size()) - drawn) +
                     " agencias mas",
                 th.sz_small, x + 10.f, maxY + 4.f, th.text_muted);
    }
}

sf::Color statusTextColor(const std::string& status)
{
    const Theme& th = g_theme;
    std::string lower = status;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });

    if (lower.find("entregado") != std::string::npos ||
        lower.find("pagado") != std::string::npos)
    {
        return th.status_ok;
    }
    if (lower.find("devuelto") != std::string::npos ||
        lower.find("retorn") != std::string::npos ||
        lower.find("cancel") != std::string::npos ||
        lower.find("fallido") != std::string::npos)
    {
        return th.status_danger;
    }
    if (lower.find("transito") != std::string::npos ||
        lower.find("reparto") != std::string::npos ||
        lower.find("pendiente") != std::string::npos)
    {
        return th.status_warn;
    }
    if (lower.find("agencia") != std::string::npos)
    {
        return th.accent_focus;
    }
    if (lower.find("registrado") != std::string::npos)
    {
        return th.text_muted;
    }
    return th.text_primary;
}

// Bitacora vertical (F5): puntos conectados, estado coloreado y sede en badge.
void drawTimeline(sf::RenderWindow& window, const sf::Font* font, float x,
                  float y, float w, float h,
                  const std::vector<HistoryRow>& rows)
{
    const Theme& th = g_theme;
    if (rows.empty())
    {
        drawText(window, font, "Escribe un codigo y pulsa Rastrear",
                 th.sz_body, x + 20.f, y + 16.f, th.text_muted);
        return;
    }

    const float rowH = 68.f;
    const float dotX = x + 24.f;
    const float maxY = y + h - 22.f;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const float rowY = y + 14.f + static_cast<float>(i) * rowH;
        if (rowY > maxY)
        {
            drawText(window, font,
                     "+ " + std::to_string(rows.size() - i) + " eventos mas",
                     th.sz_small, dotX, maxY + 6.f, th.text_muted);
            break;
        }

        const sf::Color color = statusTextColor(rows[i].status);
        if (i + 1 < rows.size())
        {
            sf::RectangleShape line(sf::Vector2f(2.f, rowH));
            line.setPosition(dotX - 1.f, rowY + 5.f);
            line.setFillColor(th.border_subtle);
            window.draw(line);
        }

        sf::CircleShape dot(5.f);
        dot.setPosition(dotX - 5.f, rowY);
        dot.setFillColor(color);
        window.draw(dot);

        const float textX = dotX + 18.f;
        drawText(window, font, rows[i].when, th.sz_small, textX, rowY - 2.f,
                 th.text_muted);
        drawText(window, font, rows[i].status, th.sz_body, textX + 150.f,
                 rowY - 3.f, color);
        if (!rows[i].agency.empty() && rows[i].agency != "-")
        {
            drawStatusBadge(window, font, x + w - 150.f, rowY - 4.f,
                            rows[i].agency, th.accent_primary);
        }

        std::string note = rows[i].note;
        const std::size_t maxChars = static_cast<std::size_t>((w - 70.f) / 7.0f);
        if (note.size() > maxChars && maxChars > 3)
        {
            note = note.substr(0, maxChars - 2) + "..";
        }
        drawText(window, font, note, th.sz_body, textX, rowY + 18.f,
                 th.text_primary);
    }
}

// Tecla dibujada como cap + descripcion (F7).
void drawKeycap(sf::RenderWindow& window, const sf::Font* font, float x,
                float y, const std::string& key, const std::string& description)
{
    const Theme& th = g_theme;
    sf::Text measure;
    measure.setFont(*font);
    measure.setString(sf::String::fromUtf8(key.begin(), key.end()));
    measure.setCharacterSize(th.sz_small);
    const float keyW = std::max(44.f, measure.getLocalBounds().width + 16.f);

    sf::RectangleShape cap(sf::Vector2f(keyW, 20.f));
    cap.setPosition(x, y);
    cap.setFillColor(th.bg_input);
    cap.setOutlineColor(th.border_subtle);
    cap.setOutlineThickness(1.f);
    window.draw(cap);
    drawText(window, font, key, th.sz_small, x + keyW / 2.f, y + 10.f,
             th.text_primary, true);
    drawText(window, font, description, th.sz_body, x + keyW + 12.f, y + 2.f,
             th.text_muted);
}

// --- Columnas de las tablas --------------------------------------------------

const std::vector<Column> kClientColumns = {{"Cedula", 100.f},
                                            {"Nombre", 210.f},
                                            {"Telefono", 120.f},
                                            {"Direccion", 300.f}};

const std::vector<Column> kAgencyColumns = {{"ID", 100.f},
                                            {"Nombre", 180.f},
                                            {"Padre", 100.f}};

const std::vector<Column> kPackageColumns = {{"Codigo", 170.f},
                                             {"Estado", 150.f},
                                             {"Pago", 150.f},
                                             {"Agencia", 150.f},
                                             {"Total", 130.f}};

void drawRegister(sf::RenderWindow& window, const sf::Font* font, const Ui& ui)
{
    const Theme& th = g_theme;

    // Dos columnas de captura: identificacion y carga a la izquierda, pago a la
    // derecha. La guia queda en una columna lateral compacta.
    drawPanel(window, font, 24.f, 96.f, 440.f, 374.f, "Datos del envio", "");
    drawSectionLabel(window, font, 40.f, 124.f, "IDENTIFICACION");
    drawSectionLabel(window, font, 40.f, 248.f, "PARTES");
    drawSectionLabel(window, font, 40.f, 372.f, "CARGA");

    drawPanel(window, font, 496.f, 96.f, 360.f, 374.f, "Pago y servicio", "");
    drawSectionLabel(window, font, 512.f, 124.f, "IMPORTE");
    drawSectionLabel(window, font, 512.f, 204.f, "COBRO Y ENTREGA");
    drawSectionLabel(window, font, 512.f, 328.f, "SERVICIO");

    for (const Field& field : ui.reg)
    {
        drawField(window, font, field, false);
    }

    const std::string result =
        ui.regMsg.empty() ? "Sin novedades." : ui.regMsg;
    drawPanel(window, font, 24.f, 530.f, 832.f, 110.f, "Resultado", result,
              ui.regMsg.empty() ? th.text_muted : messageColor(ui.regMsg));

    drawPanel(window, font, 24.f, 656.f, 832.f, 116.f, "Reglas de registro",
              "El codigo debe ser unico.  El peso va en kg (1.5) y el importe en "
              "centavos enteros (1500).  Remitente y destinatario deben existir "
              "en Clientes.  Prepago nace PAID y cobro destino nace PENDING: el "
              "recargo de 300 centavos solo se cobra a domicilio.");

    drawPanel(window, font, 880.f, 96.f, 376.f, 300.f, "Guia rapida",
              "1. Genera el codigo.  2. Escribe la agencia destino tal como "
              "aparece en Agencias.  3. Usa cedulas ya registradas en Clientes.  "
              "4. Completa peso, importe, pago, entrega y nivel.  Tab salta al "
              "siguiente campo y Enter registra el paquete.  Si algo falla, el "
              "panel Resultado dice el motivo.  Obligatorios: codigo, agencia, "
              "remitente, destinatario, peso e importe.  Pago, entrega y nivel "
              "toman 0/0/1 si los dejas vacios.");

    drawPanel(window, font, 880.f, 412.f, 376.f, 360.f, "Flujo del paquete", "");
    const char* states[5] = {"REGISTRADO", "EN TRANSITO", "EN AGENCIA",
                             "EN REPARTO", "ENTREGADO"};
    const sf::Color colors[5] = {th.text_muted, th.accent_primary,
                                 th.accent_focus, th.status_warn, th.status_ok};
    float fy = 452.f;
    for (int i = 0; i < 5; ++i)
    {
        drawStatusBadge(window, font, 902.f, fy, states[i], colors[i]);
        if (i < 4)
        {
            sf::RectangleShape link(sf::Vector2f(1.f, 16.f));
            link.setPosition(912.f, fy + 21.f);
            link.setFillColor(th.border_subtle);
            window.draw(link);
            sf::RectangleShape tip(sf::Vector2f(5.f, 5.f));
            tip.setPosition(910.f, fy + 34.f);
            tip.setFillColor(th.border_subtle);
            window.draw(tip);
        }
        fy += 46.f;
    }
    drawText(window, font, "El pago se valida antes de entregar.", th.sz_small,
             902.f, 736.f, th.text_muted);
}

void drawClients(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                 const std::vector<ClientRow>& rows)
{
    const Theme& th = g_theme;

    drawPanel(window, font, 24.f, 96.f, 440.f, 304.f, "Ficha del cliente", "");
    drawSectionLabel(window, font, 40.f, 124.f, "DATOS DEL CLIENTE");
    for (const Field& field : ui.cli)
    {
        drawField(window, font, field, false);
    }

    const std::string result =
        ui.cliMsg.empty() ? "Sin novedades." : ui.cliMsg;
    drawPanel(window, font, 24.f, 416.f, 440.f, 110.f, "Resultado", result,
              ui.cliMsg.empty() ? th.text_muted : messageColor(ui.cliMsg));

    drawPanel(window, font, 24.f, 596.f, 440.f, 176.f, "Reglas",
              "La cedula identifica al cliente y no se puede cambiar.  Los demas "
              "datos si se editan: selecciona la fila y pulsa Guardar cambios.  "
              "Nuevo limpia la ficha para dar de alta otro cliente.");

    drawPanel(window, font, 496.f, 88.f, 760.f, 668.f, "Clientes registrados",
              "");
    drawStatusBadge(window, font, 1150.f, 96.f,
                    std::to_string(rows.size()) + " registros",
                    th.accent_primary);

    drawTableHeader(window, font, kTableX, 126.f, kClientColumns);
    float y = kTableRowTop;
    int shown = 0;
    for (std::size_t i = 0; i < rows.size() && shown < 20; ++i, ++shown)
    {
        drawTableRow(window, font, kTableX, y, kClientColumns,
                     {rows[i].nationalId,
                      rows[i].firstName + " " + rows[i].lastName, rows[i].phone,
                      rows[i].address},
                     false, false, i);
        y += kTableRowH;
    }
    if (rows.empty())
    {
        drawText(window, font, "Sin clientes registrados", 14, kTableX, y,
                 th.text_muted);
    }
}

void drawAgencies(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                  const std::vector<AgencyRow>& rows)
{
    const Theme& th = g_theme;

    drawPanel(window, font, 24.f, 96.f, 440.f, 204.f,
              "Nueva agencia / renombrar", "");
    drawSectionLabel(window, font, 40.f, 124.f, "DATOS DE LA AGENCIA");
    for (const Field& field : ui.ag)
    {
        drawField(window, font, field, false);
    }

    const std::string result =
        ui.agMsg.empty() ? "Sin novedades." : ui.agMsg;
    drawPanel(window, font, 24.f, 316.f, 440.f, 110.f, "Resultado", result,
              ui.agMsg.empty() ? th.text_muted : messageColor(ui.agMsg));

    drawPanel(window, font, 24.f, 496.f, 440.f, 130.f, "Reglas",
              "Las agencias no se borran ni cambian de padre: solo se crean y se "
              "renombran.  Un ID repetido se rechaza.  El ID del padre vacio crea "
              "una agencia raiz.");

    drawPanel(window, font, 24.f, 642.f, 440.f, 130.f, "Atajos",
              "Tab: siguiente campo.  Enter: crea la agencia.  Clic en una fila de "
              "la tabla para cargarla y luego pulsa Renombrar.");

    drawPanel(window, font, 496.f, 88.f, 392.f, 668.f, "Agencias", "");
    drawStatusBadge(window, font, 780.f, 96.f,
                    std::to_string(rows.size()) + " sedes", th.accent_primary);

    drawTableHeader(window, font, kTableX, 126.f, kAgencyColumns);
    float y = kTableRowTop;
    int shown = 0;
    for (std::size_t i = 0; i < rows.size() && shown < 20; ++i, ++shown)
    {
        const AgencyRow& row = rows[i];
        drawTableRow(window, font, kTableX, y, kAgencyColumns,
                     {row.id, row.name, row.parentId.empty() ? "-" : row.parentId},
                     false, false, i);
        y += kTableRowH;
    }

    drawPanel(window, font, 904.f, 88.f, 352.f, 668.f, "Arbol jerarquico", "");
    drawAgencyTree(window, font, 916.f, 126.f, 328.f, 610.f, rows);
}

void drawOperate(sf::RenderWindow& window, const sf::Font* font, const Ui& ui,
                 const std::vector<PackageRow>& rows)
{
    const Theme& th = g_theme;

    drawPanel(window, font, 24.f, 96.f, 440.f, 150.f, "Paquete seleccionado",
              "");
    for (const Field& field : ui.op)
    {
        drawField(window, font, field, false);
    }

    // Acciones agrupadas: primero el flujo, luego lo financiero/critico.
    drawPanel(window, font, 24.f, 254.f, 440.f, 232.f, "", "");
    drawSectionLabel(window, font, 40.f, 262.f, "FLUJO");
    drawSectionLabel(window, font, 40.f, 382.f, "FINANCIERO / CRITICO");

    const std::string result =
        ui.opMsg.empty() ? "Sin novedades." : ui.opMsg;
    drawPanel(window, font, 24.f, 506.f, 440.f, 120.f, "Resultado", result,
              ui.opMsg.empty() ? th.text_muted : messageColor(ui.opMsg));

    drawPanel(window, font, 24.f, 642.f, 440.f, 130.f, "Orden del flujo",
              "Escanear saca el paquete de la sede.  A reparto solo vale a "
              "domicilio.  Entregar exige el pago al dia.  Devolver y Cancelar "
              "son la salida critica: dejan el paquete en RETORNADO.");

    drawPanel(window, font, 496.f, 88.f, 760.f, 668.f, "Paquetes", "");
    drawStatusBadge(window, font, 1140.f, 96.f,
                    std::to_string(rows.size()) + " paquetes",
                    th.accent_primary);

    drawTableHeader(window, font, kTableX, 126.f, kPackageColumns);
    float y = kTableRowTop;
    int shown = 0;
    for (std::size_t i = 0; i < rows.size() && shown < 20; ++i, ++shown)
    {
        const PackageRow& row = rows[i];
        const std::vector<sf::Color> colors = {
            th.text_primary, statusTextColor(row.status),
            statusTextColor(row.payment), th.text_muted, th.text_primary};
        drawTableRow(window, font, kTableX, y, kPackageColumns,
                     {row.code, row.status, row.payment, row.agency, row.total},
                     false, false, i, &colors);
        y += kTableRowH;
    }
    if (rows.size() > 20)
    {
        drawText(window, font, "... y " + std::to_string(rows.size() - 20) + " mas",
                 12, kTableX, y, th.text_muted);
    }
    if (rows.empty())
    {
        drawText(window, font, "Sin paquetes", 14, kTableX, y, th.text_muted);
    }
}

void drawTrack(sf::RenderWindow& window, const sf::Font* font, const Ui& ui)
{
    const Theme& th = g_theme;

    drawPanel(window, font, 24.f, 96.f, 440.f, 146.f, "Rastreo", "");
    drawSectionLabel(window, font, 40.f, 124.f, "CODIGO DEL PAQUETE");
    for (const Field& field : ui.tr)
    {
        drawField(window, font, field, false);
    }

    if (!ui.trackSummary.empty())
    {
        drawPanel(window, font, 24.f, 258.f, 440.f, 150.f, "Estado actual",
                  ui.trackSummary, th.text_primary);
    }
    else
    {
        drawPanel(window, font, 24.f, 258.f, 440.f, 150.f, "Estado actual",
                  "Todavia no rastreaste ningun paquete.", th.text_muted);
    }

    drawPanel(window, font, 24.f, 424.f, 440.f, 348.f,
              "Como leer la bitacora",
              "Cada evento es una fila vertical: arriba la fecha, debajo la nota "
              "y a la derecha la sede donde ocurrio.  El color del punto resume el "
              "estado: gris registrado, azul en transito, naranja en agencia, "
              "ambar en reparto, verde entregado y rojo devuelto.  La bitacora es "
              "append-only: no se reescribe, se anade.");

    drawPanel(window, font, 496.f, 88.f, 760.f, 668.f, "Bitacora de eventos", "");
    drawTimeline(window, font, 500.f, 120.f, 752.f, 630.f, ui.trackRows);
}

void drawReports(sf::RenderWindow& window, const sf::Font* font,
                 const GuiModel& model)
{
    const Theme& th = g_theme;

    // Conteos por estado calculados desde la fachada.
    int counts[6] = {0, 0, 0, 0, 0, 0};
    const Designar::DynArray<nodedispatch::Package> packages =
        model.core().allPackages();
    for (std::size_t i = 0; i < packages.size(); ++i)
    {
        switch (packages[i].status)
        {
        case nodedispatch::PackageStatus::REGISTERED:
            ++counts[0];
            break;
        case nodedispatch::PackageStatus::IN_TRANSIT:
            ++counts[1];
            break;
        case nodedispatch::PackageStatus::AT_LOCAL_AGENCY:
            ++counts[2];
            break;
        case nodedispatch::PackageStatus::OUT_FOR_DELIVERY:
            ++counts[3];
            break;
        case nodedispatch::PackageStatus::DELIVERED:
            ++counts[4];
            break;
        case nodedispatch::PackageStatus::RETURNED:
            ++counts[5];
            break;
        }
    }

    const int inTransit = counts[1] + counts[2] + counts[3];

    // Fila de tarjetas KPI.
    const float cardW = 290.f;
    drawKpiCard(window, font, 24.f, 96.f, cardW, 104.f, "INGRESOS COBRADOS",
                model.revenue(), th.status_ok);
    drawKpiCard(window, font, 326.f, 96.f, cardW, 104.f, "ENTREGADOS",
                std::to_string(counts[4]), th.status_ok);
    drawKpiCard(window, font, 628.f, 96.f, cardW, 104.f, "EN TRANSITO",
                std::to_string(inTransit), th.status_warn);
    drawKpiCard(window, font, 930.f, 96.f, cardW, 104.f, "DEVUELTOS",
                std::to_string(counts[5]), th.status_danger);

    // Barras por estado y totales por agencia.
    drawPanel(window, font, 24.f, 216.f, 560.f, 544.f, "Paquetes por estado", "");
    const char* labels[6] = {"Registrado", "En transito", "En agencia",
                             "En reparto",  "Entregado",   "Devuelto"};
    const sf::Color colors[6] = {th.text_muted, th.accent_primary,
                                 th.accent_focus, th.status_warn,
                                 th.status_ok, th.status_danger};
    int maxCount = 1;
    for (const int count : counts)
    {
        maxCount = std::max(maxCount, count);
    }
    float y = 264.f;
    for (int i = 0; i < 6; ++i)
    {
        drawCountBar(window, font, 48.f, y, 512.f, labels[i], counts[i],
                     maxCount, colors[i]);
        y += 78.f;
    }

    drawPanel(window, font, 596.f, 216.f, 660.f, 544.f, "Totales por agencia",
              "");
    y = 264.f;
    for (const std::string& row : toVector(model.agencyTotals()))
    {
        if (y > 730.f)
        {
            break;
        }
        drawText(window, font, row, th.sz_body, 616.f, y, th.text_primary);
        y += 26.f;
    }
}

void drawHelp(sf::RenderWindow& window, const sf::Font* font)
{
    drawPanel(window, font, 24.f, 96.f, 700.f, 380.f, "Guion de la demo (8 min)",
              "1. F2 Clientes: muestra la semilla y crea uno nuevo.  2. F3 "
              "Agencias: mira el arbol y renombra una sede.  3. F1 Registrar: "
              "genera un codigo, elige AG-CCS-CH, usa V-1 y V-4, peso 1.5, "
              "importe 1500, prepago, retiro en agencia, nivel EXPRESS.  4. F4 "
              "Operar: selecciona el paquete y pulsa Escanear con AG-CCS.  5. "
              "Escanea otra vez con AG-CCS-CH: llego a destino.  6. Pulsa "
              "Despachar.  7. Repite con un paquete de cobro destino: Despachar "
              "lo deja en reparto y Entregar falla hasta Marcar pagado.  8. F5 "
              "Rastrear: revisa la linea de tiempo.  9. F6 Reportes: ingresos y "
              "totales.  10. F8 Demo: Play/Pause, Paso, velocidad y filtros; "
              "Carga demo registra 60 paquetes y los pone en transito; Limpiar "
              "vuelve a la semilla.");

    drawPanel(window, font, 736.f, 96.f, 520.f, 380.f, "Atajos", "");
    const char* keys[12] = {"F1", "F2", "F3", "F4", "F5", "F6",
                            "F7", "F8", "Tab", "Enter", "Esc", "Clic"};
    const char* descriptions[12] = {
        "Registrar",   "Clientes", "Agencias", "Operar", "Rastrear", "Reportes",
        "Ayuda",       "Demo",     "Siguiente campo", "Accion principal",
        "Salir guardando", "Elegir pestana, campo, boton o fila"};
    float keyY = 138.f;
    for (int i = 0; i < 12; ++i)
    {
        drawKeycap(window, font, 752.f, keyY, keys[i], descriptions[i]);
        keyY += 28.f;
    }

    drawPanel(window, font, 24.f, 492.f, 700.f, 166.f, "Controles y reglas",
              "El raton elige pestanas, campos, botones y filas de tabla.  Las "
              "agencias no se borran ni cambian de padre.  La cedula de un cliente "
              "es su clave y no cambia: los demas datos si se editan.");

    drawPanel(window, font, 736.f, 492.f, 520.f, 166.f, "Memoria y guardado",
              "Todo vive en memoria y se guarda solo en nodedispatch.dat.  El "
              "boton Reiniciar demo vuelve a la semilla original.");
}

sf::Color packageStatusColor(nodedispatch::PackageStatus status)
{
    switch (status)
    {
        case nodedispatch::PackageStatus::DELIVERED:   return sf::Color(22, 163, 74);   // #16A34A
        case nodedispatch::PackageStatus::RETURNED:    return sf::Color(220, 38, 38);   // #DC2626
        case nodedispatch::PackageStatus::OUT_FOR_DELIVERY: return sf::Color(217, 119, 6); // #D97706
        case nodedispatch::PackageStatus::IN_TRANSIT:  return sf::Color(37, 99, 235);   // #2563EB
        case nodedispatch::PackageStatus::AT_LOCAL_AGENCY: return sf::Color(230, 126, 34); // #E67E22
        default:                         return sf::Color(156, 163, 175); // #9CA3AF
    }
}

// ========================================================================
// Estructuras para animación (en namespace anónimo para evitar STL en GuiModel)
// ========================================================================
struct DemoAgencyNode {
    std::string id;
    std::string name;
    std::string parentId;
    float x = 0.f;
    float y = 0.f;
    std::vector<std::string> children;
    int queueCount = 0;
    int inventoryCount = 0;
};

struct DemoDispatchAnim {
    std::string packageCode;
    std::string fromAgencyId;
    std::string toAgencyId;
    float progress = 0.f;
    float speed = 1.f;
    bool pausedAtDestination = false;
    float pauseTimer = 0.f;
    nodedispatch::PackageStatus status = nodedispatch::PackageStatus::REGISTERED;
    nodedispatch::ServiceLevel level = nodedispatch::ServiceLevel::STANDARD;
};

struct DemoScreenData {
    std::vector<DemoAgencyNode> tree;
    std::vector<DemoDispatchAnim> animations;
    bool playing = true;
    float timeScale = 1.f;
    bool showQueue = true;
    bool showInventory = true;
    bool showDelivered = true;
    bool showReturned = true;
    bool showInTransit = true;
    std::string selectedPackage;
};

void drawDemo(sf::RenderWindow& window, const sf::Font* font, Ui& ui, GuiModel& model)
{
    const Theme& th = g_theme;

    // ========================================================================
    // Construir datos desde la fachada (model.core())
    // ========================================================================
    const nodedispatch::NodeDispatch& core = model.core();
    DemoScreenData data;

    // Sincronizar controles UI -> data
    data.playing = ui.demoPlaying;
    data.timeScale = ui.demoTimeScale;
    data.showQueue = ui.demoShowQueue;
    data.showInventory = ui.demoShowInventory;
    data.showDelivered = ui.demoShowDelivered;
    data.showReturned = ui.demoShowReturned;
    data.showInTransit = ui.demoShowInTransit;
    data.selectedPackage = ui.demoSelectedPackage;

    // Construir nodos del árbol desde la fachada
    const Designar::DynArray<nodedispatch::Agency> allAgencies = core.listAgencies();
    std::unordered_map<std::string, int> idToIndex;

    data.tree.reserve(allAgencies.size());
    for (std::size_t i = 0; i < allAgencies.size(); ++i)
    {
        DemoAgencyNode node;
        node.id = allAgencies[i].id;
        node.name = allAgencies[i].name;
        node.parentId = allAgencies[i].parentId;
        data.tree.push_back(std::move(node));
        idToIndex[data.tree.back().id] = static_cast<int>(data.tree.size() - 1);
    }

    // Contar paquetes por agencia (cola e inventario)
    const Designar::DynArray<nodedispatch::Package> allPackages = core.allPackages();
    for (std::size_t i = 0; i < allPackages.size(); ++i)
    {
        const nodedispatch::Package& pkg = allPackages[i];
        auto it = idToIndex.find(pkg.targetAgencyId);
        if (it != idToIndex.end())
        {
            DemoAgencyNode& node = data.tree[it->second];
            if (pkg.status == nodedispatch::PackageStatus::OUT_FOR_DELIVERY)
                node.queueCount++;
            else if (pkg.status == nodedispatch::PackageStatus::AT_LOCAL_AGENCY)
                node.inventoryCount++;
        }
    }

    // Layout simple del árbol (horizontal por nivel)
    const float hGap = 180.f;
    const float vGap = 110.f;
    const float startX = 200.f;
    const float startY = 70.f;

    // Construir hijos
    for (auto& node : data.tree)
    {
        node.children.clear();
    }
    for (const auto& node : data.tree)
    {
        if (!node.parentId.empty())
        {
            auto pit = idToIndex.find(node.parentId);
            if (pit != idToIndex.end())
                data.tree[pit->second].children.push_back(node.id);
        }
    }

    // DFS layout
    std::function<void(const std::string&, float, float, int)> layout =
        [&](const std::string& id, float x, float y, int depth)
        {
            int idx = idToIndex[id];
            data.tree[idx].x = x;
            data.tree[idx].y = y;

            float childX = x - (data.tree[idx].children.size() - 1) * hGap / 2.f;
            for (const std::string& childId : data.tree[idx].children)
            {
                layout(childId, childX, y + vGap, depth + 1);
                childX += hGap;
            }
        };

    int rootIndex = 0;
    for (const auto& node : data.tree)
    {
        if (node.parentId.empty())
        {
            layout(node.id, startX + static_cast<float>(rootIndex) * 420.f,
                   startY, 0);
            ++rootIndex;
        }
    }

    // Centrar el bosque en el canvas para no dejar la mitad derecha vacia.
    if (!data.tree.empty())
    {
        float minX = data.tree[0].x;
        float maxX = data.tree[0].x;
        float minY = data.tree[0].y;
        float maxY = data.tree[0].y;
        for (const auto& node : data.tree)
        {
            minX = std::min(minX, node.x);
            maxX = std::max(maxX, node.x);
            minY = std::min(minY, node.y);
            maxY = std::max(maxY, node.y);
        }
        const float canvasWidth =
            kWindowW - (kDemoPanelX + kDemoPanelW + 24.f) - 16.f;
        const float canvasHeight = kWindowH - kDemoTop - 16.f - 56.f;
        const float shiftX = canvasWidth * 0.5f - (minX + maxX) * 0.5f;
        const float shiftY =
            canvasHeight * 0.5f - (minY + maxY) * 0.5f - 10.f;
        for (auto& node : data.tree)
        {
            node.x += shiftX;
            node.y += shiftY;
        }
    }

    // Animaciones: paquetes en tránsito o en reparto
    auto levelSpeed = [](nodedispatch::ServiceLevel level) -> float {
        switch (level)
        {
            case nodedispatch::ServiceLevel::EXPRESS_24H: return 2.5f;
            case nodedispatch::ServiceLevel::PRIORITY:    return 1.5f;
            default:                                      return 1.0f;
        }
    };

    for (std::size_t i = 0; i < allPackages.size(); ++i)
    {
        const nodedispatch::Package& pkg = allPackages[i];
        if (pkg.status == nodedispatch::PackageStatus::IN_TRANSIT ||
            pkg.status == nodedispatch::PackageStatus::OUT_FOR_DELIVERY ||
            pkg.status == nodedispatch::PackageStatus::AT_LOCAL_AGENCY)
        {
            DemoDispatchAnim anim;
            anim.packageCode = pkg.trackingCode;
            anim.fromAgencyId = "AG-CCS"; // origen simplificado
            anim.toAgencyId = pkg.targetAgencyId;
            anim.progress = (pkg.status == nodedispatch::PackageStatus::IN_TRANSIT) ? 0.3f :
                            (pkg.status == nodedispatch::PackageStatus::OUT_FOR_DELIVERY) ? 0.8f : 1.0f;
            anim.speed = levelSpeed(pkg.serviceLevel);
            anim.status = pkg.status;
            anim.level = pkg.serviceLevel;
            data.animations.push_back(std::move(anim));
        }
    }

    // ========================================================================
    // Actualizar animaciones (dt)
    // ========================================================================
    static sf::Clock demoClock;
    float dt = demoClock.restart().asSeconds() * data.timeScale;
    if (!data.playing)
    {
        // "Paso" deja demoLastTime en -1: avanza exactamente un frame.
        dt = ui.demoLastTime < 0.f ? 1.f / 60.f : 0.f;
    }
    ui.demoLastTime = 0.f;

    // Avanzar animaciones
    for (auto& anim : data.animations)
    {
        if (anim.pausedAtDestination)
        {
            anim.pauseTimer -= dt;
            if (anim.pauseTimer <= 0.f)
            {
                anim.pausedAtDestination = false;
                anim.progress = 1.f; // completar
            }
        }
        else if (anim.progress < 1.f)
        {
            anim.progress += dt * 0.8f * anim.speed;
            if (anim.progress >= 1.f)
            {
                anim.progress = 1.f;
                anim.pausedAtDestination = true;
                anim.pauseTimer = 0.5f; // pausa en destino
            }
        }
    }

    // Limpiar animaciones completadas
    data.animations.erase(
        std::remove_if(data.animations.begin(), data.animations.end(),
            [](const DemoDispatchAnim& a) { return a.progress >= 1.f && !a.pausedAtDestination; }),
        data.animations.end());

    // Panel izquierdo: fondo, slider, filtros y leyenda. Los botones los dibuja
    // main con buttonsFor() en estas mismas coordenadas.
    drawPanel(window, font, kDemoPanelX, kDemoTop, kDemoPanelW,
              kWindowH - kDemoTop - 16.f, "CONTROLES DEMO", "");

    // Velocidad (slider)
    drawText(window, font,
             "Velocidad: " +
                 std::to_string(static_cast<int>(data.timeScale * 100.f)) + "%",
             th.sz_body, kDemoSliderX, kDemoSliderY - 26.f, th.text_primary);
    sf::RectangleShape sliderBg(sf::Vector2f(kDemoSliderW, 6.f));
    sliderBg.setPosition(kDemoSliderX, kDemoSliderY);
    sliderBg.setFillColor(th.bg_input);
    window.draw(sliderBg);
    const float sliderVal = (data.timeScale - 0.25f) / (4.f - 0.25f);
    sf::RectangleShape sliderFg(sf::Vector2f(kDemoSliderW * sliderVal, 6.f));
    sliderFg.setPosition(kDemoSliderX, kDemoSliderY);
    sliderFg.setFillColor(th.accent_focus);
    window.draw(sliderFg);
    sf::CircleShape knob(7.f);
    knob.setPosition(kDemoSliderX + kDemoSliderW * sliderVal - 7.f,
                     kDemoSliderY - 4.f);
    knob.setFillColor(th.accent_focus);
    knob.setOutlineColor(th.bg_panel);
    knob.setOutlineThickness(2.f);
    window.draw(knob);

    // Filtros
    drawText(window, font, "Filtros", th.sz_h1, 24.f, 280.f, th.text_primary);
    float y = kDemoFilterY;

    struct FilterOpt { const char* label; bool* var; };
    FilterOpt filters[] = {
        {"Cola (OUT_FOR_DELIVERY)", &ui.demoShowQueue},
        {"Inventario (AT_LOCAL)", &ui.demoShowInventory},
        {"En transito (IN_TRANSIT)", &ui.demoShowInTransit},
        {"Entregados (DELIVERED)", &ui.demoShowDelivered},
        {"Devueltos (RETURNED)", &ui.demoShowReturned},
    };
    for (auto& f : filters)
    {
        // Checkbox
        sf::RectangleShape box(sf::Vector2f(18.f, 18.f));
        box.setPosition(24.f, y);
        box.setFillColor(*f.var ? th.accent_focus : th.bg_input);
        box.setOutlineColor(*f.var ? th.accent_focus : th.border_subtle);
        box.setOutlineThickness(1.5f);
        window.draw(box);
        if (*f.var)
        {
            drawText(window, font, "\u2713", th.sz_body, 26.f, y - 1.f, th.text_primary, true);
        }
        drawText(window, font, f.label, th.sz_body, 52.f, y, th.text_primary);
        y += 26.f;
    }

    y = 496.f;

    // Leyenda estados
    drawText(window, font, "Estados", th.sz_h1, 24.f, y, th.text_primary);
    y += 28.f;
    struct LegendItem { const char* label; sf::Color color; };
    LegendItem legends[] = {
        {"Registrado", th.text_muted},
        {"En transito", th.accent_primary},
        {"En agencia", th.accent_focus},
        {"En reparto", th.status_warn},
        {"Entregado", th.status_ok},
        {"Devuelto", th.status_danger},
    };
    for (auto& l : legends)
    {
        sf::CircleShape dot(6.f);
        dot.setPosition(24.f, y + 2.f);
        dot.setFillColor(l.color);
        window.draw(dot);
        drawText(window, font, l.label, th.sz_body, 40.f, y, th.text_primary);
        y += 22.f;
    }

    // Panel derecho: árbol + animaciones
    float canvasX = kDemoPanelX + kDemoPanelW + 24.f;
    float canvasY = kDemoTop;
    float canvasW = kWindowW - canvasX - 16.f;
    float canvasH = kWindowH - kDemoTop - 16.f;

    // Fondo canvas
    sf::RectangleShape canvasBg(sf::Vector2f(canvasW, canvasH));
    canvasBg.setPosition(canvasX, canvasY);
    canvasBg.setFillColor(th.bg_canvas);
    canvasBg.setOutlineColor(th.border_subtle);
    canvasBg.setOutlineThickness(1.f);
    window.draw(canvasBg);

    // Dibujar aristas (líneas padre-hijo)
    for (const auto& node : data.tree)
    {
        if (!node.parentId.empty())
        {
            auto it = std::find_if(data.tree.begin(), data.tree.end(),
                [&](const DemoAgencyNode& n) { return n.id == node.parentId; });
            if (it != data.tree.end())
            {
                sf::VertexArray line(sf::Lines, 2);
                line[0].position = sf::Vector2f(canvasX + it->x, canvasY + it->y);
                line[1].position = sf::Vector2f(canvasX + node.x, canvasY + node.y);
                line[0].color = th.border_subtle;
                line[1].color = th.border_subtle;
                window.draw(line);
            }
        }
    }

    // Dibujar nodos
    for (const auto& node : data.tree)
    {
        float nx = canvasX + node.x;
        float ny = canvasY + node.y;
        const float radius = 22.f;

        // Círculo del nodo
        sf::CircleShape circle(radius);
        circle.setPosition(nx - radius, ny - radius);
        circle.setFillColor(th.bg_panel);
        circle.setOutlineColor(th.accent_focus);
        circle.setOutlineThickness(2.f);
        window.draw(circle);

        // Nombre abreviado
        std::string shortName = node.name;
        if (shortName.size() > 10) shortName = shortName.substr(0, 8) + "..";
        drawText(window, font, shortName, th.sz_small, nx, ny - radius - 16.f, th.text_primary, true);

        // Badges cola/inventario
        if (ui.demoShowQueue && node.queueCount > 0)
        {
            drawStatusBadge(window, font, nx - radius, ny + radius + 4.f,
                           std::to_string(node.queueCount), th.status_warn);
        }
        if (ui.demoShowInventory && node.inventoryCount > 0)
        {
            float bx = ui.demoShowQueue && node.queueCount > 0 ? nx + radius - 30.f : nx - radius;
            drawStatusBadge(window, font, bx, ny + radius + 4.f,
                           std::to_string(node.inventoryCount), th.accent_focus);
        }
    }

    // Dibujar paquetes en movimiento. Solo los primeros llevan etiqueta: con
    // decenas de paquetes los codigos se solapan y no se leen.
    using AgencyNode = DemoAgencyNode;
    for (std::size_t index = 0; index < data.animations.size(); ++index)
    {
        const DemoDispatchAnim& anim = data.animations[index];
        auto fromIt = std::find_if(data.tree.begin(), data.tree.end(),
            [&](const AgencyNode& n) { return n.id == anim.fromAgencyId; });
        auto toIt = std::find_if(data.tree.begin(), data.tree.end(),
            [&](const AgencyNode& n) { return n.id == anim.toAgencyId; });

        if (fromIt != data.tree.end() && toIt != data.tree.end())
        {
            float fx = canvasX + fromIt->x;
            float fy = canvasY + fromIt->y;
            float tx = canvasX + toIt->x;
            float ty = canvasY + toIt->y;

            // Interpolación con easing (cubic in-out)
            float t = anim.progress;
            float eased = t * t * (3.f - 2.f * t);
            float px = fx + (tx - fx) * eased;
            float py = fy + (ty - fy) * eased;

            // Color según estado
            sf::Color pkgColor = packageStatusColor(anim.status);

            // Paquete en movimiento
            sf::CircleShape pkg(8.f);
            pkg.setPosition(px - 8.f, py - 8.f);
            pkg.setFillColor(pkgColor);
            pkg.setOutlineColor(sf::Color::White);
            pkg.setOutlineThickness(1.5f);
            window.draw(pkg);

            if (index == 0)
            {
                drawText(window, font, anim.packageCode, th.sz_small, px,
                         py - 16.f, th.text_primary, true);
            }
        }
    }

    // HUD de metricas al pie del canvas.
    drawPanel(window, font, canvasX, canvasY + canvasH - 44.f, canvasW, 36.f, "",
              "");
    drawText(window, font,
             "Paquetes en animacion: " +
                 std::to_string(data.animations.size()),
             th.sz_body, canvasX + 16.f, canvasY + canvasH - 38.f, th.text_primary);
    drawText(window, font, "Nodos en arbol: " + std::to_string(data.tree.size()),
             th.sz_body, canvasX + 300.f, canvasY + canvasH - 38.f, th.text_muted);
    drawText(window, font, data.playing ? "PLAY" : "PAUSE", th.sz_body,
             canvasX + canvasW - 100.f, canvasY + canvasH - 38.f,
             data.playing ? th.status_ok : th.status_warn, true);
}

// Orden, ancho y origen de las pestanas. Lo usan el dibujo y el clic para que
// una pestana se vea donde se puede pulsar.
const Screen kTabScreens[8] = {Screen::Register, Screen::Clients,
                               Screen::Agencies, Screen::Operate,
                               Screen::Track,    Screen::Reports,
                               Screen::Help,     Screen::Demo};
const char* kScreenTitles[8] = {"Registrar", "Clientes", "Agencias", "Operar",
                                "Rastrear",  "Reportes", "Ayuda",    "Demo"};
const float kTabFirstX = 16.f;
const float kTabStep = 118.f;
const float kTabWidth = 110.f;
const float kTabY = 8.f;
const float kTabHeight = 38.f;

void drawTabBar(sf::RenderWindow& window, const sf::Font* font, Screen active)
{
    const Theme& th = g_theme;
    const char* labels[8] = {"F1 Registrar", "F2 Clientes", "F3 Agencias",
                             "F4 Operar",     "F5 Rastrear", "F6 Reportes",
                             "F7 Ayuda",      "F8 Demo"};

    // Fondo de la barra superior
    sf::RectangleShape barBg(sf::Vector2f(kWindowW - 32.f, kTabHeight + 16.f));
    barBg.setPosition(16.f, 0.f);
    barBg.setFillColor(th.bg_panel);
    barBg.setOutlineColor(th.border_subtle);
    barBg.setOutlineThickness(1.f);
    window.draw(barBg);

    for (int i = 0; i < 8; ++i)
    {
        const float x = kTabFirstX + static_cast<float>(i) * kTabStep;
        const bool isActive = kTabScreens[i] == active;

        sf::RectangleShape tab(sf::Vector2f(kTabWidth, kTabHeight));
        tab.setPosition(x, kTabY);
        tab.setFillColor(isActive ? sf::Color(th.accent_focus.r, th.accent_focus.g, th.accent_focus.b, 40) : sf::Color::Transparent);
        tab.setOutlineColor(isActive ? th.accent_focus : sf::Color::Transparent);
        tab.setOutlineThickness(isActive ? 2.f : 0.f);
        window.draw(tab);

        // Indicador inferior animado
        if (isActive)
        {
            sf::RectangleShape indicator(sf::Vector2f(kTabWidth - 16.f, 3.f));
            indicator.setPosition(x + 8.f, kTabY + kTabHeight - 3.f);
            indicator.setFillColor(th.accent_focus);
            window.draw(indicator);
        }

        drawText(window, font, labels[i], th.sz_body, x + kTabWidth / 2.f, kTabY + kTabHeight / 2.f,
                 isActive ? th.accent_focus : th.text_muted, true);
    }

    // Título y estado a la derecha
    drawText(window, font, "NodeDispatch", th.sz_title, kWindowW - 304.f, 14.f,
             th.text_primary);
    drawText(window, font, "MEMORIA  \xB7  AUTO-GUARDADO", th.sz_small,
             kWindowW - 304.f, 38.f, th.text_muted);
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

    case A_DEMO_PLAY:
        ui.demoPlaying = !ui.demoPlaying;
        break;

    case A_DEMO_STEP:
        if (!ui.demoPlaying)
        {
            // Un paso manual se maneja en drawDemo
            ui.demoLastTime = -1.f; // forzar step
        }
        break;

    case A_DEMO_LOAD:
    {
        nodedispatch::NodeDispatch& core = model.core();
        const Designar::DynArray<nodedispatch::Client> clients = core.listClients();
        const Designar::DynArray<nodedispatch::Agency> agencies = core.listAgencies();

        if (clients.size() >= 2 && agencies.size() >= 1)
        {
            std::vector<std::string> clientIds;
            clientIds.reserve(clients.size());
            for (std::size_t i = 0; i < clients.size(); ++i)
                clientIds.push_back(clients[i].nationalId);

            std::vector<std::string> agencyIds;
            agencyIds.reserve(agencies.size());
            for (std::size_t i = 0; i < agencies.size(); ++i)
                agencyIds.push_back(agencies[i].id);

            std::mt19937 rng(static_cast<unsigned>(std::time(nullptr)));
            std::uniform_int_distribution<int> distClient(0, static_cast<int>(clientIds.size()) - 1);
            std::uniform_int_distribution<int> distAgency(0, static_cast<int>(agencyIds.size()) - 1);
            std::uniform_int_distribution<int> distLevel(1, 3);
            std::uniform_int_distribution<int> distBool(0, 1);
            std::uniform_real_distribution<double> distWeight(0.5, 5.0);
            std::uniform_int_distribution<int> distBaseCents(500, 5000);

            for (int i = 0; i < 60; ++i)
            {
                nodedispatch::Package pkg;
                pkg.trackingCode = core.generateTrackingCode();
                pkg.senderId = clientIds[distClient(rng)];
                pkg.receiverId = clientIds[distClient(rng)];
                pkg.targetAgencyId = agencyIds[distAgency(rng)];
                pkg.weightKg = distWeight(rng);
                pkg.baseCents = distBaseCents(rng);
                pkg.deliverySurchargeCents = distBool(rng) ? 300 : 0;
                pkg.paymentType = distBool(rng) ? nodedispatch::PaymentType::CASH_ON_DELIVERY : nodedispatch::PaymentType::PREPAID;
                pkg.deliveryMethod = pkg.deliverySurchargeCents > 0 ? nodedispatch::DeliveryMethod::HOME_DELIVERY : nodedispatch::DeliveryMethod::AGENCY_PICKUP;
                pkg.serviceLevel = static_cast<nodedispatch::ServiceLevel>(distLevel(rng));

                core.registerPackage(pkg);

                // Escanear inmediatamente para poner en tránsito
                if (distBool(rng))
                {
                    core.scanPackage(pkg.trackingCode, "AG-CCS");
                }
            }
        }
        ui.demoPlaying = true;
        ui.demoTimeScale = 2.f;
        break;
    }

    case A_DEMO_RESET:
        model.resetDemo();
        ui.demoPlaying = true;
        ui.demoTimeScale = 1.f;
        ui.demoSelectedPackage.clear();
        ui.regMsg.clear();
        ui.cliMsg.clear();
        ui.agMsg.clear();
        ui.opMsg.clear();
        ui.trMsg.clear();
        ui.trackSummary.clear();
        ui.trackRows.clear();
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
    case Screen::Demo:
        break;
    }
}

void initUi(Ui& ui)
{
    // F1: dos columnas de captura. Izquierda: identificacion, partes y carga;
    // derecha: importe, cobro, entrega y servicio.
    ui.reg.push_back(makeField("Codigo de rastreo", "pulsa Generar codigo",
                               40.f, 148.f, 408.f, 42.f));
    ui.reg.push_back(makeField("Agencia destino", "AG-CCS-CH", 40.f, 194.f,
                               408.f, 42.f));
    ui.reg.push_back(makeField("Cedula del remitente", "V-1", 40.f, 272.f,
                               408.f, 42.f));
    ui.reg.push_back(makeField("Cedula del destinatario", "V-2", 40.f, 318.f,
                               408.f, 42.f));
    ui.reg.push_back(makeField("Peso (kg)", "1.5", 40.f, 396.f, 408.f, 42.f));
    ui.reg.push_back(makeField("Importe base (centavos)", "1500", 512.f, 148.f,
                               328.f, 42.f));
    ui.reg.push_back(makeField("Pago (1 = cobro destino, 0 = prepago)", "0",
                               512.f, 228.f, 328.f, 42.f));
    ui.reg.push_back(makeField("Entrega (1 = domicilio, 0 = agencia)", "0",
                               512.f, 274.f, 328.f, 42.f));
    ui.reg.push_back(makeField("Nivel (1 EXPRESS, 2 PRIORIDAD, 3 ESTANDAR)", "1",
                               512.f, 352.f, 328.f, 42.f));

    const char* clientLabels[5] = {"Cedula", "Nombre", "Apellido", "Telefono",
                                   "Direccion"};
    for (int i = 0; i < 5; ++i)
    {
        float y = 148.f + static_cast<float>(i) * 46.f;
        ui.cli.push_back(makeField(clientLabels[i], "", 44.f, y, 396.f, 42.f));
    }

    const char* agencyLabels[3] = {"ID de la agencia", "Nombre", "ID del padre"};
    const char* agencyHints[3] = {"AG-NUEVA", "Nombre visible",
                                  "vacio = agencia raiz"};
    for (int i = 0; i < 3; ++i)
    {
        float y = 148.f + static_cast<float>(i) * 46.f;
        ui.ag.push_back(
            makeField(agencyLabels[i], agencyHints[i], 44.f, y, 396.f, 42.f));
    }

    ui.op.push_back(makeField("Codigo del paquete", "selecciona o escribe", 44.f,
                              140.f, 396.f, 42.f));
    ui.op.push_back(makeField("Agencia", "AG-CCS-CH", 44.f, 186.f, 396.f, 42.f));

    ui.tr.push_back(
        makeField("Codigo de rastreo", "ND-2026000001", 44.f, 140.f, 396.f, 42.f));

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
                case sf::Keyboard::F8:
                    ui.screen = Screen::Demo;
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
                for (int i = 0; i < 8; ++i)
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
                    if (!actionDisabled(button.action, ui) &&
                        contains(button, mx, my))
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

                // Camino los controles de la demo (F8): slider y filtros.
                if (ui.screen == Screen::Demo)
                {
                    if (mx >= kDemoSliderX &&
                        mx <= kDemoSliderX + kDemoSliderW &&
                        my >= kDemoSliderY - 10.f && my <= kDemoSliderY + 16.f)
                    {
                        const float ratio =
                            std::min(std::max((mx - kDemoSliderX) / kDemoSliderW,
                                              0.f),
                                     1.f);
                        ui.demoTimeScale = 0.25f + ratio * 3.75f;
                    }

                    bool* filters[5] = {&ui.demoShowQueue, &ui.demoShowInventory,
                                        &ui.demoShowInTransit,
                                        &ui.demoShowDelivered,
                                        &ui.demoShowReturned};
                    for (int i = 0; i < 5; ++i)
                    {
                        const float filterY =
                            kDemoFilterY + static_cast<float>(i) * kDemoFilterStep;
                        if (mx >= 24.f && mx <= 272.f && my >= filterY &&
                            my <= filterY + 20.f)
                        {
                            *filters[i] = !*filters[i];
                        }
                    }
                }

                // Filas de las tablas (de arriba abajo, en el mismo orden que
                // las dibuja cada pantalla).
                if (mx >= 472.f && mx <= 1260.f && my >= kTableRowTop)
                {
                    const int index = static_cast<int>(
                        (my - kTableRowTop) / kTableRowH);

                    if (ui.screen == Screen::Clients)
                    {
                        const int total = static_cast<int>(model.clients().size());
                        if (index >= 0 && index < total && index < 20)
                        {
                            handleAction(A_SELECT_CLIENT + index, ui, model);
                        }
                    }
                    else if (ui.screen == Screen::Agencies)
                    {
                        const int total = static_cast<int>(model.agencies().size());
                        if (index >= 0 && index < total && index < 20)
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

        window.clear(g_theme.bg_canvas);

        drawTabBar(window, fontPtr, ui.screen);

        int screenIndex = 0;
        for (int i = 0; i < 8; ++i)
        {
            if (kTabScreens[i] == ui.screen)
            {
                screenIndex = i;
            }
        }
        drawText(window, fontPtr, kScreenTitles[screenIndex], g_theme.sz_title,
                 20.f, 62.f, g_theme.text_primary);
        drawText(window, fontPtr,
                 "Logistica en memoria · datos de demostracion · Guardado automatico",
                 g_theme.sz_small, 220.f, 70.f, g_theme.text_muted);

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
            drawAgencies(window, fontPtr, ui, toVector(model.agencies()));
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
        case Screen::Demo:
            drawDemo(window, fontPtr, ui, model);
            break;
        }

        // Botones al final para que el hover use la posicion actual del raton.
        for (const Button& button : buttonsFor(ui.screen))
        {
            drawButton(window, fontPtr, button, contains(button, mx, my),
                       actionDisabled(button.action, ui),
                       variantFor(button.action));
        }

        window.display();
    }

    return 0;
}
