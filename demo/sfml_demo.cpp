// -----------------------------------------------------------------------------
// NodeDispatch - Demo SFML (S4.1)
//
// Cuatro pantallas funcionales conectadas a la fachada NodeDispatch a traves
// de GuiModel (S4.1). La CLI sigue siendo la presentacion obligatoria; esto
// es el extra grafico.
// -----------------------------------------------------------------------------

#include <SFML/Graphics.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "gui_model.hpp"

namespace {

constexpr float kNodeRadius = 18.f;
constexpr float kIndentX = 46.f;
constexpr float kRowHeight = 40.f;
constexpr float kTreeOriginX = 110.f;
constexpr float kTreeOriginY = 190.f;
constexpr int kMaxDepth = 32;

const sf::Color kBackground(26, 28, 38);
const sf::Color kPanel(40, 44, 58);
const sf::Color kBorder(88, 96, 120);
const sf::Color kAccent(70, 130, 210);
const sf::Color kText(226, 228, 236);
const sf::Color kMuted(150, 156, 172);
const sf::Color kError(220, 80, 80);
const sf::Color kSuccess(80, 200, 120);

enum class Screen { Register, Track, Dispatch, Reports };

struct RowAnchor {
    float x = 0.f;
    float y = 0.f;
    bool valid = false;
};

struct TextField {
    std::string label;
    std::string value;
    std::string hint;
    float x, y, w, h;
    bool active = false;
};

// Lee un importe en centavos sin lanzar: un solo caracter no digito lo invalida.
// Sustituye a std::stoll, que lanzaria y tumbaria la GUI con una entrada mala.
bool parseCents(const std::string& text, std::int64_t& out)
{
    if (text.empty() || text.size() > 15) {
        return false;
    }
    std::int64_t value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

void drawText(sf::RenderWindow& window,
              const sf::Font* font,
              const std::string& value,
              unsigned size,
              float x,
              float y,
              sf::Color color,
              bool centered = false)
{
    if (font == nullptr) return;
    sf::Text text;
    text.setFont(*font);
    text.setString(value);
    text.setCharacterSize(size);
    text.setFillColor(color);
    if (centered) {
        const sf::FloatRect bounds = text.getLocalBounds();
        text.setOrigin(bounds.left + bounds.width / 2.f,
                       bounds.top + bounds.height / 2.f);
    }
    text.setPosition(x, y);
    window.draw(text);
}

void drawPanel(sf::RenderWindow& window,
               const sf::Font* font,
               float x, float y, float w, float h,
               const std::string& title,
               const std::string& body,
               sf::Color bodyColor = kMuted)
{
    sf::RectangleShape box(sf::Vector2f(w, h));
    box.setPosition(x, y);
    box.setFillColor(kPanel);
    box.setOutlineColor(kBorder);
    box.setOutlineThickness(1.f);
    window.draw(box);
    drawText(window, font, title, 15, x + 16.f, y + 14.f, kText);

    // sf::Text no interpreta '\n': se parte el texto por palabras para que no
    // se salga del panel.
    const std::size_t maxChars = static_cast<std::size_t>((w - 32.f) / 7.5f);
    std::istringstream words(body);
    std::string word;
    std::string line;
    float ty = y + 40.f;
    while (words >> word) {
        if (!line.empty() && line.size() + 1 + word.size() > maxChars) {
            drawText(window, font, line, 13, x + 16.f, ty, bodyColor);
            ty += 20.f;
            line.clear();
        }
        if (!line.empty()) {
            line += ' ';
        }
        line += word;
    }
    if (!line.empty()) {
        drawText(window, font, line, 13, x + 16.f, ty, bodyColor);
    }
}

void drawNode(sf::RenderWindow& window,
              const sf::Font* font,
              const std::string& name,
              float x, float y,
              bool isRoot)
{
    sf::CircleShape circle(kNodeRadius);
    circle.setOrigin(kNodeRadius, kNodeRadius);
    circle.setPosition(x, y);
    circle.setFillColor(isRoot ? kAccent : sf::Color(58, 92, 142));
    circle.setOutlineColor(sf::Color(220, 220, 228));
    circle.setOutlineThickness(2.f);
    window.draw(circle);
    drawText(window, font, name, 13, x, y, sf::Color::White, true);
}

void drawLink(sf::RenderWindow& window, float x1, float y1, float x2, float y2)
{
    const sf::Color grey(112, 118, 140);
    sf::Vertex line[2] = {
        sf::Vertex(sf::Vector2f(x1, y1), grey),
        sf::Vertex(sf::Vector2f(x2, y2), grey)
    };
    window.draw(line, 2, sf::Lines);
}

void drawTreeFromLines(sf::RenderWindow& window,
                       const sf::Font* font,
                       const std::vector<std::pair<int, std::string>>& lines)
{
    RowAnchor anchors[kMaxDepth];
    // Una fila por linea del preorden; la profundidad solo decide la X. Sin
    // estado estatico: cada frame recalcula las posiciones desde cero.
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const int depth = lines[i].first;
        if (depth < 0 || depth >= kMaxDepth) continue;

        const float x = kTreeOriginX + static_cast<float>(depth) * kIndentX;
        const float y = kTreeOriginY + static_cast<float>(i + 1) * kRowHeight;

        if (depth > 0 && anchors[depth - 1].valid) {
            drawLink(window, anchors[depth - 1].x, anchors[depth - 1].y, x, y);
        }

        drawNode(window, font, lines[i].second, x, y, depth == 0);
        anchors[depth] = {x, y, true};
    }
}

void drawTabBar(sf::RenderWindow& window, const sf::Font* font, Screen active)
{
    const char* labels[4] = {"F1 Registrar", "F2 Rastrear", "F3 Despachar", "F4 Reportes"};
    const Screen screens[4] = {Screen::Register, Screen::Track, Screen::Dispatch, Screen::Reports};

    for (int i = 0; i < 4; ++i) {
        const float x = 30.f + static_cast<float>(i) * 190.f;
        const bool isActive = screens[i] == active;

        sf::RectangleShape tab(sf::Vector2f(180.f, 42.f));
        tab.setPosition(x, 24.f);
        tab.setFillColor(isActive ? kAccent : kPanel);
        tab.setOutlineColor(kBorder);
        tab.setOutlineThickness(1.f);
        window.draw(tab);

        drawText(window, font, labels[i], 15, x + 90.f, 45.f,
                 isActive ? sf::Color::White : kMuted, true);
    }
}

void drawRegisterScreen(sf::RenderWindow& window,
                        const sf::Font* font,
                        const std::array<TextField, 7>& fields,
                        const std::string& message)
{
    const char* labels[7] = {"Codigo", "Agencia", "Remitente", "Destinatario",
                             "Centavos base", "COD? (1/0)", "Domicilio? (1/0)"};
    const float startY = 96.f;
    for (int i = 0; i < 7; ++i) {
        const float y = startY + static_cast<float>(i) * 70.f;
        sf::RectangleShape box(sf::Vector2f(420.f, 50.f));
        box.setPosition(30.f, y);
        box.setFillColor(fields[i].active ? sf::Color(60, 70, 95) : kPanel);
        box.setOutlineColor(fields[i].active ? kAccent : kBorder);
        box.setOutlineThickness(fields[i].active ? 2.f : 1.f);
        window.draw(box);

        drawText(window, font, labels[i], 13, 40.f, y + 4.f, kMuted);
        drawText(window, font, fields[i].value + (fields[i].active ? "_" : ""),
                 16, 40.f, y + 22.f, kText);
    }
    if (!message.empty()) {
        sf::Color c = message.rfind("OK", 0) == 0 ? kSuccess : kError;
        drawText(window, font, message, 16, 30.f, startY + 7 * 70.f + 10.f, c);
    }
    drawText(window, font, "Enter envia | Tab siguiente campo | F1-F4 pantallas | ESC salir",
             13, 30.f, startY + 7 * 70.f + 40.f, kMuted);
}

void drawTrackScreen(sf::RenderWindow& window,
                     const sf::Font* font,
                     const TextField& field,
                     const std::string& result)
{
    drawPanel(window, font, 30.f, 96.f, 480.f, 60.f,
              "Codigo de rastreo", field.value + (field.active ? "_" : ""));
    if (!result.empty()) {
        const sf::Color c = result.rfind("ERROR", 0) == 0 ? kError : kText;
        drawPanel(window, font, 30.f, 180.f, 480.f, 200.f, "Resultado", result, c);
    }
}

void drawDispatchScreen(sf::RenderWindow& window,
                        const sf::Font* font,
                        const std::string& treeText,
                        const TextField& agencyField,
                        const std::string& dispatchMsg)
{
    drawText(window, font, "Arbol de agencias", 16, 30.f, 96.f, kText);
    // Parsear lineas del arbol.
    std::vector<std::pair<int, std::string>> lines;
    std::istringstream iss(treeText);
    std::string line;
    while (std::getline(iss, line)) {
        int depth = 0;
        while (depth < static_cast<int>(line.size()) && line[depth] == ' ') ++depth;
        depth /= 2;
        lines.emplace_back(depth, line.substr(depth * 2));
    }
    drawTreeFromLines(window, font, lines);

    drawPanel(window, font, 620.f, 96.f, 360.f, 70.f,
              "Agencia (ID)", agencyField.value + (agencyField.active ? "_" : ""));
    if (!dispatchMsg.empty()) {
        const sf::Color c = dispatchMsg.rfind("ERROR", 0) == 0 ? kError : kSuccess;
        drawPanel(window, font, 620.f, 186.f, 360.f, 120.f, "Despacho", dispatchMsg, c);
    }
}

void drawReportsScreen(sf::RenderWindow& window,
                       const sf::Font* font,
                       const std::string& revenue,
                       const std::string& status,
                       const std::string& agencyReport)
{
    drawPanel(window, font, 30.f, 96.f, 960.f, 70.f, "Ingresos totales", revenue);
    drawPanel(window, font, 30.f, 186.f, 460.f, 200.f, "Por estado", status);
    drawPanel(window, font, 510.f, 186.f, 480.f, 200.f, "Por agencia (AG-CCS-CH)", agencyReport);
}

} // namespace

int main()
{
    using nodedispatch::GuiModel;

    GuiModel model;

    sf::RenderWindow window(sf::VideoMode(1024, 700),
                            "NodeDispatch - nodedispatch_gui (S4.1)");
    window.setFramerateLimit(60);

    sf::Font font;
    bool hasFont = font.loadFromFile("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    if (!hasFont) {
        hasFont = font.loadFromFile("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
    }
    if (!hasFont) {
        std::cerr << "Aviso: sin fuente TTF; el texto no se dibujara.\n";
    }
    const sf::Font* fontPtr = hasFont ? &font : nullptr;

    // Estado de UI
    Screen screen = Screen::Register;
    std::array<TextField, 7> regFields{};
    const char* regHints[7] = {"ND-AAAA-000001", "AG-CCS-CH", "V-1", "V-2", "1500", "0=prepago 1=COD", "0=agencia 1=domicilio"};
    for (int i = 0; i < 7; ++i) {
        regFields[i].hint = regHints[i];
        regFields[i].x = 30.f; regFields[i].y = 0;
        regFields[i].w = 420.f; regFields[i].h = 50.f;
    }
    int regActiveIdx = 0;
    regFields[0].active = true;
    std::string regMsg;

    TextField trackField;
    trackField.x = 30.f; trackField.w = 480.f;
    std::string trackResult;

    TextField dispatchAgency;
    dispatchAgency.x = 620.f; dispatchAgency.w = 360.f;
    dispatchAgency.value = "AG-CCS-CH";
    std::string dispatchMsg;

    // Pre-cargar arbol y reportes iniciales
    std::string treeText = model.agencyTree();
    std::string revenueText = model.revenueReport();
    std::string statusText = model.statusReport();
    std::string agencyText = model.agencyReport("AG-CCS-CH");

    while (window.isOpen()) {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) {
                window.close();
            }

            if (event.type == sf::Event::KeyPressed) {
                switch (event.key.code) {
                    case sf::Keyboard::Escape:
                        window.close();
                        break;
                    // F1..F4 y no los digitos: en los campos de texto hay que
                    // poder escribir numeros (importes, IDs) sin cambiar de pantalla.
                    case sf::Keyboard::F1: screen = Screen::Register; break;
                    case sf::Keyboard::F2: screen = Screen::Track; break;
                    case sf::Keyboard::F3: screen = Screen::Dispatch; break;
                    case sf::Keyboard::F4: screen = Screen::Reports; break;
                    case sf::Keyboard::Tab:
                        // En Registrar, Tab recorre los campos; en el resto, cambia de pantalla.
                        if (screen == Screen::Register) {
                            for (auto& f : regFields) f.active = false;
                            regActiveIdx = (regActiveIdx + 1) % 7;
                            regFields[regActiveIdx].active = true;
                        } else {
                            screen = static_cast<Screen>((static_cast<int>(screen) + 1) % 4);
                        }
                        break;
                    default: break;
                }

                // Enter en Registrar
                if (screen == Screen::Register && event.key.code == sf::Keyboard::Enter) {
                    std::int64_t baseCents = 0;
                    if (regFields[0].value.empty()) {
                        regMsg = "ERROR: codigo vacio";
                    } else if (!parseCents(regFields[4].value, baseCents)) {
                        regMsg = "ERROR: importe invalido (solo digitos, en centavos)";
                    } else {
                        const bool isCod = regFields[5].value == "1";
                        const bool home = regFields[6].value == "1";
                        const int level = 1; // EXPRESS_24H por defecto
                        regMsg = model.registerPackage(
                            regFields[0].value, regFields[1].value,
                            regFields[2].value, regFields[3].value,
                            baseCents, isCod, home, level);
                        // Limpiar campos
                        for (auto& f : regFields) f.value.clear();
                        regActiveIdx = 0;
                        for (auto& f : regFields) f.active = false;
                        regFields[0].active = true;
                        // Actualizar reportes y arbol
                        revenueText = model.revenueReport();
                        statusText = model.statusReport();
                        agencyText = model.agencyReport("AG-CCS-CH");
                        treeText = model.agencyTree();
                    }
                }

                // Enter en Rastrear
                if (screen == Screen::Track && event.key.code == sf::Keyboard::Enter) {
                    trackResult = model.track(trackField.value);
                }

                // Enter en Despachar
                if (screen == Screen::Dispatch && event.key.code == sf::Keyboard::Enter) {
                    dispatchMsg = model.dispatch(dispatchAgency.value);
                    // Actualizar todo
                    revenueText = model.revenueReport();
                    statusText = model.statusReport();
                    agencyText = model.agencyReport(dispatchAgency.value);
                    treeText = model.agencyTree();
                }

                // Backspace
                if (event.key.code == sf::Keyboard::Backspace) {
                    if (screen == Screen::Register && regActiveIdx >= 0 && regActiveIdx < 7) {
                        auto& f = regFields[regActiveIdx];
                        if (!f.value.empty()) f.value.pop_back();
                    } else if (screen == Screen::Track) {
                        if (!trackField.value.empty()) trackField.value.pop_back();
                    } else if (screen == Screen::Dispatch) {
                        if (!dispatchAgency.value.empty()) dispatchAgency.value.pop_back();
                    }
                }
            }

            if (event.type == sf::Event::TextEntered) {
                char c = static_cast<char>(event.text.unicode);
                if (c >= 32 && c < 127) { // imprimible ASCII
                    if (screen == Screen::Register && regActiveIdx >= 0 && regActiveIdx < 7) {
                        regFields[regActiveIdx].value += c;
                    } else if (screen == Screen::Track) {
                        trackField.value += c;
                    } else if (screen == Screen::Dispatch) {
                        dispatchAgency.value += c;
                    }
                }
            }

            // Click para cambiar campo activo en Registrar
            if (event.type == sf::Event::MouseButtonPressed && screen == Screen::Register) {
                float mx = static_cast<float>(event.mouseButton.x);
                float my = static_cast<float>(event.mouseButton.y);
                const float startY = 96.f;
                for (int i = 0; i < 7; ++i) {
                    float y = startY + static_cast<float>(i) * 70.f;
                    if (mx >= 30.f && mx <= 450.f && my >= y && my <= y + 50.f) {
                        for (auto& f : regFields) f.active = false;
                        regFields[i].active = true;
                        regActiveIdx = i;
                        break;
                    }
                }
            }
        }

        window.clear(kBackground);

        drawText(window, fontPtr, "NodeDispatch", 20, 30.f, 60.f, kText);
        drawText(window, fontPtr,
                 "4 pantallas | F1-F4 o Tab para cambiar | ESC para salir",
                 13, 620.f, 62.f, kMuted);

        drawTabBar(window, fontPtr, screen);

        switch (screen) {
            case Screen::Register:
                drawRegisterScreen(window, fontPtr, regFields, regMsg);
                break;
            case Screen::Track:
                drawTrackScreen(window, fontPtr, trackField, trackResult);
                break;
            case Screen::Dispatch:
                drawDispatchScreen(window, fontPtr, treeText, dispatchAgency, dispatchMsg);
                break;
            case Screen::Reports:
                drawReportsScreen(window, fontPtr, revenueText, statusText, agencyText);
                break;
        }

        window.display();
    }

    return 0;
}
