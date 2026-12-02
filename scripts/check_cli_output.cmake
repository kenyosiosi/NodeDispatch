# Compara el transcript completo de un guion de la CLI con el esperado (S3.11).
#
# Uso:
#   cmake -DCLI=<binario> -DSCRIPT=<guion> -DEXPECTED=<transcript> \
#         -P scripts/check_cli_output.cmake
#
# Se compara la salida completa y en orden: un comando que deje de imprimir su
# linea, o que cambie de mensaje, rompe el test. PASS_REGULAR_EXPRESSION no
# sirve para esto porque es una lista OR: basta que una sola frase coincida.

execute_process(
    COMMAND "${CLI}" --script "${SCRIPT}"
    OUTPUT_VARIABLE actual
    ERROR_VARIABLE err
    RESULT_VARIABLE rc)

if(NOT rc EQUAL 0)
    message(FATAL_ERROR "la CLI termino con codigo ${rc}\n${err}")
endif()

file(READ "${EXPECTED}" expected)

# Windows traduce '\n' a '\r\n' en la salida de texto: se normaliza antes de
# comparar para que el mismo transcript valga en los tres sistemas.
string(REPLACE "\r\n" "\n" actual "${actual}")
string(REPLACE "\r\n" "\n" expected "${expected}")

if(NOT actual STREQUAL expected)
    message(FATAL_ERROR
        "la salida de la CLI no coincide con ${EXPECTED}\n"
        "--- esperado ---\n${expected}\n--- obtenido ---\n${actual}")
endif()

message(STATUS "transcript identico a ${EXPECTED}")
