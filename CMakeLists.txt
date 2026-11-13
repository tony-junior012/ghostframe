cmake_minimum_required(VERSION 3.16)
project(ghostframe C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Módulos do núcleo (tudo, menos main.c, menu.c e testes.c)
add_library(nucleo STATIC bits.c checksum.c imagem.c pacote.c stego.c)
target_compile_options(nucleo PRIVATE -Wall -Wextra -pedantic)

# Programa principal
add_executable(ghostframe main.c menu.c)
target_link_libraries(ghostframe nucleo)
target_compile_options(ghostframe PRIVATE -Wall -Wextra -pedantic)

# Testes automáticos (têm a sua própria main)
add_executable(testes testes.c)
target_link_libraries(testes nucleo)
target_compile_options(testes PRIVATE -Wall -Wextra -pedantic)