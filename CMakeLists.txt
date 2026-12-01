cmake_minimum_required(VERSION 3.16)
project(ghostframe C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Módulos do núcleo (tudo, menos main.c, menu.c, testes.c e a interface gráfica)
add_library(nucleo STATIC
        raiz.c
        bits.c checksum.c imagem.c
        sha256.c aleatorio.c cifra.c
        pacote.c stego.c
        arquivo.c registro.c metricas.c selo.c rastreio.c)
target_compile_options(nucleo PRIVATE -Wall -Wextra -pedantic)
# metricas.c usa log10 (biblioteca matemática); no Windows ela já vem junto
if(NOT MSVC)
    target_link_libraries(nucleo PUBLIC m)
endif()
# aleatorio.c usa BCryptGenRandom (gerador de numeros aleatorios do Windows)
if(WIN32)
    target_link_libraries(nucleo PUBLIC bcrypt)
endif()

# Programa principal (menu de terminal: plano B da apresentação)
# Grava em raiz_gerada.h o caminho da pasta do projeto: o programa usa isso para
# sempre trabalhar nela (saida/, exemplos/), mesmo executado de cmake-build-debug.
configure_file(raiz_gerada.h.in ${CMAKE_BINARY_DIR}/raiz_gerada.h @ONLY)
target_include_directories(nucleo PRIVATE ${CMAKE_BINARY_DIR})

add_executable(ghostframe main.c menu.c)
target_link_libraries(ghostframe nucleo)
target_compile_options(ghostframe PRIVATE -Wall -Wextra -pedantic)

# Testes automáticos (têm a sua própria main)
add_executable(testes testes.c)
target_link_libraries(testes nucleo)
target_compile_options(testes PRIVATE -Wall -Wextra -pedantic)

# Interface gráfica (raylib 5.5). O código da raylib já vem junto no projeto
# (externo/raylib-5.5-fonte.zip): nada é baixado da internet. Para desligar a interface: -DGHOSTFRAME_GUI=OFF
option(GHOSTFRAME_GUI "Compilar a interface grafica (raylib vem junto no projeto)" ON)
if(GHOSTFRAME_GUI)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    # O código da raylib está em externo/raylib-5.5-fonte.zip. O CMake extrai o .zip uma
    # vez (no Windows, em %LOCALAPPDATA%, porque alguns discos recusam a extração do
    # tar: "Can't restore time") e usa a pasta extraída.
    if(WIN32 AND DEFINED ENV{LOCALAPPDATA})
        file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/ghostframe_deps" GF_BASE)
    else()
        set(GF_BASE "${CMAKE_BINARY_DIR}/deps")
    endif()
    set(GF_RAYLIB_DIR "${GF_BASE}/raylib-5.5")
    if(NOT EXISTS "${GF_RAYLIB_DIR}/CMakeLists.txt")
        message(STATUS "Extraindo a raylib para ${GF_BASE} ...")
        file(ARCHIVE_EXTRACT INPUT "${CMAKE_SOURCE_DIR}/externo/raylib-5.5-fonte.zip"
             DESTINATION "${GF_BASE}" TOUCH)
    endif()
    if(NOT EXISTS "${GF_RAYLIB_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Não consegui extrair externo/raylib-5.5-fonte.zip para ${GF_BASE}. "
                            "Extraia o .zip manualmente para essa pasta (deve ficar ${GF_RAYLIB_DIR}).")
    endif()
    add_subdirectory("${GF_RAYLIB_DIR}" raylib_build)

    # Janelas nativas "Abrir/Salvar" (tinyfiledialogs, licença zlib): compilada à parte,
    # com as próprias regras, porque é código de terceiros.
    add_library(tinyfd STATIC externo/tinyfiledialogs.c)
    set_target_properties(tinyfd PROPERTIES C_EXTENSIONS ON)
    if(WIN32)
        target_link_libraries(tinyfd PUBLIC comdlg32 ole32)
    endif()

    get_filename_component(GF_COMPILADOR_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
    add_executable(ghostframe_gui main_gui.c gui.c ui.c marca.c dialogos.c)
    target_link_libraries(ghostframe_gui nucleo tinyfd raylib)
    if(WIN32)
        # Icone do .exe e da janela: o windres so converte o .res pronto (recursos/)
        # num objeto; assim nao roda o pre-processador, que falha em pastas com espaco.
        find_program(GF_WINDRES NAMES windres HINTS "${GF_COMPILADOR_DIR}" REQUIRED)
        set(GF_ICONE "${CMAKE_BINARY_DIR}/icone.obj")
        add_custom_command(OUTPUT "${GF_ICONE}"
                COMMAND "${GF_WINDRES}" -J res -O coff -i ghostframe.res -o "${GF_ICONE}"
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/recursos"
                DEPENDS "${CMAKE_SOURCE_DIR}/recursos/ghostframe.res"
                VERBATIM)
        target_sources(ghostframe_gui PRIVATE "${GF_ICONE}")
        target_link_libraries(ghostframe_gui shell32)   # main_gui.c: argumentos em UTF-8
    endif()
    target_compile_options(ghostframe_gui PRIVATE -Wall -Wextra -pedantic)
endif()
