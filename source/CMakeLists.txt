cmake_minimum_required(VERSION 3.16)
project(Platformer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Coloque main.cpp, level.csv e este CMakeLists.txt NA MESMA PASTA dos headers e
# .cpp do projeto (Vector2D, Transform2D, Collision2D, RigidBody2D, TileMap,
# BehaviorTree, Dungeon2D...). Todos os .cpp da pasta entram na compilação.
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

# NPC.hpp usa sf::Sprite com construtor padrão: exige SFML 2.x.
find_package(SFML 2.5 REQUIRED COMPONENTS graphics window system)

add_executable(platformer ${GAME_SOURCES})
target_include_directories(platformer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(platformer PRIVATE sfml-graphics sfml-window sfml-system)

# O jogo lê level.csv do diretório de execução.
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/level.csv ${CMAKE_BINARY_DIR}/level.csv COPYONLY)
