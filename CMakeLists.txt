cmake_minimum_required(VERSION 3.20)

project(NodeDispatch
    VERSION 1.1.0
    DESCRIPTION "Core Engine de Logistica y Distribucion de Paquetes"
    LANGUAGES CXX)

# -----------------------------------------------------------------------------
# Estandar y configuracion general
# -----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Tipo de build" FORCE)
endif()

# -----------------------------------------------------------------------------
# Dependencia obligatoria: DeSiGNAR v4.0.1 (C++17)
#
# DeSiGNAR no es header-only: se compila como libreria estatica con el target
# Designar::Designar. Se desactivan sus pruebas y ejemplos para no arrastrar
# tiempo de build ni dependencias ajenas al proyecto.
# -----------------------------------------------------------------------------
include(FetchContent)

set(DESIGNAR_BUILD_TESTS        OFF CACHE BOOL "" FORCE)
set(DESIGNAR_BUILD_SAMPLES      OFF CACHE BOOL "" FORCE)
set(DESIGNAR_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(Designar
    GIT_REPOSITORY https://github.com/R3mmurd/DeSiGNAR.git
    GIT_TAG        v4.0.1
    GIT_PROGRESS   TRUE)

FetchContent_MakeAvailable(Designar)

# -----------------------------------------------------------------------------
# SFML (S3.10): interfaz grafica, entregable del proyecto.
# ON por defecto: la GUI es el producto; el nucleo sigue sin depender de SFML.
# Con OFF solo se compilan nucleo, tests y CLI.
# -----------------------------------------------------------------------------
option(BUILD_SFML "Construir la GUI SFML" ON)

if(BUILD_SFML)
    message(STATUS "SFML habilitado: descargando version fijada...")
    # SFML estatico: el ZIP de Linux es un solo binario, sin librerias que cazar.
    set(BUILD_SHARED_LIBS       OFF CACHE BOOL "" FORCE)
    # Solo necesitamos graphics, window, system. Audio requiere OpenAL y no lo usamos.
    set(SFML_BUILD_AUDIO        OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_EXAMPLES     OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_DOC          OFF CACHE BOOL "" FORCE)
    set(SFML_INSTALL_PKGCONFIG  OFF CACHE BOOL "" FORCE)

    # DeSiGNAR expone _ITERATOR_DEBUG_LEVEL=0 en su interfaz INTERFACE y lo
    # propaga a todo el proyecto. SFML debe compilarse con el mismo valor o el
    # enlace Debug en MSVC falla con LNK2038 (SFML se anade despues y hereda).
    if(MSVC)
        add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0)
    endif()

    FetchContent_Declare(sfml
        GIT_REPOSITORY https://github.com/SFML/SFML.git
        GIT_TAG        2.6.1
        GIT_PROGRESS   TRUE)

    FetchContent_MakeAvailable(sfml)

    # Tratar cabeceras de SFML como sistema para no ensuciar warnings propios.
    if(TARGET sfml-graphics)
        set_target_properties(sfml-graphics sfml-window sfml-system PROPERTIES
            INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "$<BUILD_INTERFACE:${sfml_SOURCE_DIR}/include>")
    endif()
endif()

# -----------------------------------------------------------------------------
# Nucleo de NodeDispatch
#
# Libreria estatica con los modulos implementados. Las cabeceras publicas se
# exponen a traves de `include/`.
# -----------------------------------------------------------------------------

# DeSiGNAR es codigo de terceros: sus cabeceras se tratan como "sistema" para
# que sus propias advertencias no ensucien el build de NodeDispatch.
if(DEFINED designar_SOURCE_DIR)
    set_target_properties(Designar PROPERTIES
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "$<BUILD_INTERFACE:${designar_SOURCE_DIR}/include>")
endif()

add_library(nodedispatch_warnings INTERFACE)
if(MSVC)
    # /utf-8 evita C4819 con los comentarios en español y fija la codificacion
    # de los literales (MSVC asume la pagina de codigo activa del sistema).
    target_compile_options(nodedispatch_warnings INTERFACE /W4 /utf-8)
else()
    target_compile_options(nodedispatch_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_library(nodedispatch_core STATIC
    src/reports.cpp
    src/audit_log.cpp
    src/node_dispatch.cpp
    src/client_index.cpp
    src/dispatch_cmp.cpp
    src/dispatch_queue.cpp
    src/geographic_hierarchy.cpp
    src/inventory_index.cpp
    src/tracking_code.cpp
    src/tracking_engine.cpp)
target_include_directories(nodedispatch_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(nodedispatch_core PUBLIC cxx_std_17)
target_link_libraries(nodedispatch_core PUBLIC Designar::Designar)
target_link_libraries(nodedispatch_core PRIVATE nodedispatch_warnings)

# -----------------------------------------------------------------------------
# Pruebas
# -----------------------------------------------------------------------------
include(CTest)

if(BUILD_TESTING)
    # doctest: framework de cabecera unica para las pruebas del nucleo (SDD 9).
    # Se fija el tag, igual que DeSiGNAR, para que el build sea reproducible.
    set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
    set(DOCTEST_WITH_MAIN_IN_STATIC_LIB OFF CACHE BOOL "" FORCE)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)

    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG        v2.5.3
        GIT_PROGRESS   TRUE)

    FetchContent_MakeAvailable(doctest)

    # doctest es codigo de terceros: sus cabeceras se tratan como "sistema" para
    # que sus propias advertencias no ensucien el build de NodeDispatch.
    if(TARGET doctest)
        set_target_properties(doctest PROPERTIES
            INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "$<BUILD_INTERFACE:${doctest_SOURCE_DIR}>")
    endif()

    # Suite principal: un solo ejecutable con todos los TEST_CASE del dominio.
    add_executable(nodedispatch_tests
        tests/audit_log_test.cpp
        tests/client_index_test.cpp
        tests/dispatch_cmp_test.cpp
        tests/dispatch_queue_test.cpp
        tests/doctest_main.cpp
        tests/snapshot_test.cpp
        tests/reports_test.cpp
        tests/e2e_test.cpp
        tests/facade_test.cpp
        tests/fachada_estados_test.cpp
        tests/finanzas_test.cpp
        tests/framework_test.cpp
        tests/gui_model_test.cpp
        tests/hierarchy_test.cpp
        tests/inventory_test.cpp
        tests/node_dispatch_test.cpp
        tests/registro_test.cpp
        tests/tracking_code_test.cpp
        tests/tracking_engine_test.cpp
        tests/trazabilidad_test.cpp
        tests/transitions_test.cpp
        tests/types_test.cpp)
    target_link_libraries(nodedispatch_tests PRIVATE
        nodedispatch_gui_model nodedispatch_core nodedispatch_warnings doctest::doctest)

    # Un caso de CTest por cada TEST_CASE, con el prefijo "unit.".
    include("${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")
    doctest_discover_tests(nodedispatch_tests TEST_PREFIX "unit.")

    # S1.0: smoke test de las cinco estructuras de DeSiGNAR.
    add_executable(smoke_test tests/smoke_test.cpp)
    target_link_libraries(smoke_test PRIVATE nodedispatch_core nodedispatch_warnings)
    add_test(NAME smoke_test COMMAND smoke_test)

endif()

# -----------------------------------------------------------------------------
# Modelo de presentacion (S4.1): logica pura sin SFML, testeable con doctest.
# Se compila SIEMPRE (fuera de BUILD_SFML) para que los tests del modelo
# corran en el pipeline principal (build-and-test).
# -----------------------------------------------------------------------------
add_library(nodedispatch_gui_model STATIC
    demo/gui_model.cpp)
target_include_directories(nodedispatch_gui_model PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/demo>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(nodedispatch_gui_model PUBLIC cxx_std_17)
target_link_libraries(nodedispatch_gui_model PRIVATE nodedispatch_core nodedispatch_warnings)

# -----------------------------------------------------------------------------
# CLI (S3.11): presentacion obligatoria del MVP (SDD 6.7).
# Lee un guion de ordenes por stdin o con --script <archivo>, para que
# scripts/demo.sh produzca un transcript reproducible.
# -----------------------------------------------------------------------------
add_executable(nodedispatch_cli src/cli_main.cpp)
target_link_libraries(nodedispatch_cli PRIVATE nodedispatch_core nodedispatch_warnings)

if(BUILD_TESTING)
    # Recorrido completo de la CLI sobre un guion fijo: si algo del dominio se
    # rompe, la demo deja de correr y este test falla.
    add_test(NAME cli_demo
        COMMAND nodedispatch_cli --script
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/cli_demo.txt")

    # S3.11: guion de regresion con los rechazos del contrato y la norma COD.
    # La CLI no distingue exit codes por comando, asi que se compara el
    # transcript completo contra scripts/cli_edge_cases.expected. No se usa
    # PASS_REGULAR_EXPRESSION: es una lista OR y basta una frase para pasar.
    add_test(NAME cli_edge_cases
        COMMAND ${CMAKE_COMMAND}
            -DCLI=$<TARGET_FILE:nodedispatch_cli>
            -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/scripts/cli_edge_cases.txt
            -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/scripts/cli_edge_cases.expected
            -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_cli_output.cmake)
endif()

# -----------------------------------------------------------------------------
# Demo SFML (S3.10): solo si BUILD_SFML=ON.
# Vive en demo/ para no meter SFML ni punto flotante en el nucleo.
# -----------------------------------------------------------------------------
if(BUILD_SFML)
    add_executable(nodedispatch_gui demo/sfml_demo.cpp)
    target_link_libraries(nodedispatch_gui PRIVATE
        nodedispatch_gui_model nodedispatch_core nodedispatch_warnings
        sfml-graphics sfml-window sfml-system)

    # El runtime de C++ viaja en el binario: el ZIP no exige la libstdc++ de
    # GCC 13 en la distro del cliente. Solo GCC: clang rechaza -static-libgcc.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_link_options(nodedispatch_gui PRIVATE
            -static-libstdc++ -static-libgcc)
    endif()

    # La GUI busca la fuente junto al ejecutable; asi build/ y el ZIP se
    # comportan igual sin copiar archivos a mano.
    add_custom_command(TARGET nodedispatch_gui POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets
            $<TARGET_FILE_DIR:nodedispatch_gui>/assets)
endif()

# -----------------------------------------------------------------------------
# Benchmarks (S4.4): mide insert/search en estructuras DeSiGNAR.
# Se compila siempre; se ejecuta manualmente con build Release.
# -----------------------------------------------------------------------------
add_executable(nodedispatch_benchmarks benchmarks/benchmarks.cpp)
# Incluye nodedispatch_core para medir tambien operaciones del dominio
# (AuditLog::history), no solo las estructuras de DeSiGNAR.
target_link_libraries(nodedispatch_benchmarks PRIVATE nodedispatch_core)
target_compile_features(nodedispatch_benchmarks PRIVATE cxx_std_17)
# Solo en Release: en Debug MSVC usa /RTC1, que es incompatible con /O2.
# Los benchmarks se reportan con build Release; el resto de configuraciones
# compila el target sin forzar optimizacion.
target_compile_options(nodedispatch_benchmarks PRIVATE
    $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-O2>
    $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-march=native>)
