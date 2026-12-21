cmake_minimum_required(VERSION 3.16)
project(LR5_Shop LANGUAGES CXX)

add_executable(shop main.cpp shop_facade.cpp shop_base.cpp shop_orders.cpp
    shop_commands.cpp logging.cpp tests.cpp shop_snapshot.cpp shop_storage.cpp lab5.cpp)
target_compile_features(shop PRIVATE cxx_std_17)

if (MSVC)
    target_compile_options(shop PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(shop PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()
add_test(NAME lab4_regression COMMAND shop --test)
add_test(NAME lab5_snapshots COMMAND shop --test-lab5)
