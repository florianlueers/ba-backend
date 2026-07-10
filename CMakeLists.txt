cmake_minimum_required(VERSION 3.16)
project(codegen_api CXX)

set(CMAKE_CXX_STANDARD 23)

find_package(Drogon CONFIG REQUIRED)

# Header-only freddy
add_library(freddy INTERFACE)
target_include_directories(freddy INTERFACE ${CMAKE_SOURCE_DIR}/freddy/include)

# Sammle alle Quell- und Header-Dateien
file(GLOB_RECURSE SRC "controllers/*.cc" "main.cc")

# Erstelle das ausführbare Ziel
add_executable(codegen_api ${SRC})
target_include_directories(codegen_api PRIVATE ${CMAKE_SOURCE_DIR}/controllers)
target_link_libraries(codegen_api PRIVATE Drogon::Drogon freddy)
