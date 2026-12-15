// -----------------------------------------------------------------------------
// NodeDispatch - Interfaz grafica (SFML 2.6)
//
// Ocho pantallas conectadas a la fachada a traves de GuiModel: registrar,
// clientes, agencias, operar, rastrear, reportes, ayuda y la demo animada de

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(__linux__)
    #include <unistd.h>      // readlink
    #include <limits.h>      // PATH_MAX
#elif defined(_WIN32)
    #ifndef NOMINMAX
    #define NOMINMAX         // windows.h define min/max y rompe std::max
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN  // nb30.h (via windows.h) define REGISTERED y DUPLICATE
    #endif
    #include <windows.h>     // GetModuleFileNameW, WideCharToMultiByte
    #include <limits.h>      // MAX_PATH
#elif defined(__APPLE__)
    #include <mach-o/dyld.h> // _NSGetExecutablePath
    #include <limits.h>      // PATH_MAX
#endif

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

    // Demo / Animación (B4)
    bool demoPlaying = true;
    float demoTimeScale = 1.f;
    bool demoShowQueue = true;
    bool demoShowInventory = true;
    bool demoShowDelivered = true;
    bool demoShowReturned = true;
    bool demoShowInTransit = true;
    std::string demoSelectedPackage;
    std::string demoMsg;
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
        return ButtonVariant::Primary;

    case A_OP_RETURN:
    case A_OP_CANCEL:
        return ButtonVariant::Danger;

    case A_CLI_NEW:
    case A_AG_RENAME:
    case A_OP_PAID:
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
    if (font == nullptr)
    {
        return;
    }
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
        return {{leftX, 676.f, 220.f, btnH, "Restablecer datos de ejemplo", A_RESET}};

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
    if (font == nullptr)
    {
        return;
    }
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
              "totales.  9. F7 Ayuda: reinicia a los datos de ejemplo.");

    drawPanel(window, font, 736.f, 96.f, 520.f, 380.f, "Atajos", "");
    const char* keys[11] = {"F1", "F2", "F3", "F4", "F5", "F6",
                            "F7", "Tab", "Enter", "Esc", "Clic"};
    const char* descriptions[11] = {
        "Registrar",   "Clientes", "Agencias", "Operar", "Rastrear", "Reportes",
        "Ayuda",       "Siguiente campo", "Accion principal",
        "Salir guardando", "Elegir pestana, campo, boton o fila"};
    float keyY = 138.f;
    for (int i = 0; i < 11; ++i)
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
              "boton Reiniciar semilla vuelve a la semilla original.");
}
const Screen kTabScreens[7] = {Screen::Register, Screen::Clients,
                               Screen::Agencies, Screen::Operate,
                               Screen::Track,    Screen::Reports,
                               Screen::Help};
const char* kScreenTitles[7] = {"Registrar", "Clientes", "Agencias", "Operar",
                                "Rastrear",  "Reportes", "Ayuda"};
const float kTabFirstX = 16.f;
const float kTabStep = 118.f;
const float kTabWidth = 110.f;
const float kTabY = 8.f;
const float kTabHeight = 38.f;

void drawTabBar(sf::RenderWindow& window, const sf::Font* font, Screen active)
{
    const Theme& th = g_theme;
    const char* labels[7] = {"F1 Registrar", "F2 Clientes", "F3 Agencias",
                             "F4 Operar",     "F5 Rastrear", "F6 Reportes",
                             "F7 Ayuda"};

    // Fondo de la barra superior
    sf::RectangleShape barBg(sf::Vector2f(kWindowW - 32.f, kTabHeight + 16.f));
    barBg.setPosition(16.f, 0.f);
    barBg.setFillColor(th.bg_panel);
    barBg.setOutlineColor(th.border_subtle);
    barBg.setOutlineThickness(1.f);
    window.draw(barBg);

    for (int i = 0; i < 7; ++i)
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
        ui.reg[0].value = model.peekTrackingCode();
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
        model.resetSeed();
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
        makeField("Codigo de rastreo", "ND-20260101-000001", 44.f, 140.f, 396.f,
                  42.f));

    focusField(ui, 0);
}

} // namespace

int main()
{
    GuiModel model;
    model.load(); // si hay nodedispatch.dat, continua la sesion anterior

    sf::RenderWindow window(sf::VideoMode(1280, 800),
                            "NodeDispatch - logistica en memoria");
    window.setFramerateLimit(60);

    // La fuente se busca junto al ejecutable (ruta resuelta por SO),
    // luego en rutas del sistema Linux, y si todo falla se desactiva texto.
    std::string directory;

#if defined(__linux__)
    // Linux: /proc/self/exe
    char exePath[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (len != -1)
    {
        exePath[len] = '\0';
        const char* slash = std::strrchr(exePath, '/');
        if (slash)
            directory = std::string(exePath, slash - exePath + 1);
    }
#elif defined(_WIN32)
    // Windows: GetModuleFileNameW
    wchar_t exePathW[MAX_PATH];
    DWORD lenW = GetModuleFileNameW(nullptr, exePathW, MAX_PATH);
    if (lenW != 0 && lenW < MAX_PATH)
    {
        exePathW[lenW] = L'\0';
        int needed = WideCharToMultiByte(CP_UTF8, 0, exePathW, -1, nullptr, 0, nullptr, nullptr);
        if (needed > 0)
        {
            std::string exePath(needed, '\0');
            WideCharToMultiByte(CP_UTF8, 0, exePathW, -1, exePath.data(), needed, nullptr, nullptr);
            if (!exePath.empty() && exePath.back() == '\0') exePath.pop_back();
            const char* slash = std::strrchr(exePath.c_str(), '\\');
            if (!slash) slash = std::strrchr(exePath.c_str(), '/');
            if (slash)
                directory = std::string(exePath.c_str(), slash - exePath.c_str() + 1);
        }
    }
#elif defined(__APPLE__)
    // macOS: _NSGetExecutablePath
    char exePath[PATH_MAX];
    uint32_t size = PATH_MAX;
    if (_NSGetExecutablePath(exePath, &size) == 0)
    {
        const char* slash = std::strrchr(exePath, '/');
        if (slash)
            directory = std::string(exePath, slash - exePath + 1);
    }
#endif

    sf::Font font;
    bool hasFont = false;

    if (!directory.empty())
    {
        hasFont = font.loadFromFile(directory + "assets/DejaVuSans.ttf");
    }

    // Fallback: rutas del sistema (solo Linux)
#if defined(__linux__)
    if (!hasFont)
    {
        hasFont = font.loadFromFile("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    }
    if (!hasFont)
    {
        hasFont = font.loadFromFile("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    }
#endif

    if (!hasFont)
    {
        std::cerr << "Aviso: fuente DejaVuSans.ttf no encontrada; el texto se deshabilitara.\n";
    }
    const sf::Font* fontPtr = hasFont ? &font : nullptr;

    Ui ui;
    initUi(ui);

    if (fontPtr == nullptr)
    {
        window.setTitle("NodeDispatch - Sin fuente (texto deshabilitado)");
    }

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
        for (int i = 0; i < 7; ++i)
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
