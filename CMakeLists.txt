cmake_minimum_required(VERSION 3.16)
project(PS4TurkishStorePreview LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL2 REQUIRED)
find_package(SDL2_ttf REQUIRED)
find_package(SDL2_image REQUIRED)
find_package(CURL REQUIRED)

add_executable(trstore_preview
    src/main.cpp
    src/catalog.cpp
    src/network.cpp
    src/ps4_platform.cpp
)

target_link_libraries(trstore_preview PRIVATE
    SDL2::SDL2
    SDL2_ttf::SDL2_ttf
    SDL2_image::SDL2_image
    CURL::libcurl
)
