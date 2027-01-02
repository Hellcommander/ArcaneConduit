cmake_minimum_required(VERSION 3.25)
project(AetherguardCombat LANGUAGES CXX)

add_library(aetherguard_combat STATIC Combat.cpp Catalog.cpp)
target_include_directories(aetherguard_combat PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(aetherguard_combat PUBLIC cxx_std_20)

add_executable(aetherguard_combat_check CombatCheck.cpp)
target_link_libraries(aetherguard_combat_check PRIVATE aetherguard_combat)
enable_testing()
add_test(NAME aetherguard_combat_check
         COMMAND aetherguard_combat_check "${CMAKE_CURRENT_SOURCE_DIR}/Movesets")
