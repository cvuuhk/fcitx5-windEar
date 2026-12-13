cmake_minimum_required(VERSION 3.16)
project(fcitx5-windEar VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Fcitx5Core REQUIRED)

add_library(windEar MODULE src/windEar.cpp)
target_link_libraries(windEar PRIVATE Fcitx5::Core)
target_compile_options(windEar PRIVATE -Wall -Wextra)

install(TARGETS windEar
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/fcitx5
)

install(FILES windEar.conf
    DESTINATION ${CMAKE_INSTALL_DATADIR}/fcitx5/addon
)

install(FILES README.md LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/fcitx5-windEar
)
