# SPDX-License-Identifier: LGPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)
project(akpim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

find_package(Qt6 REQUIRED COMPONENTS Core)
find_package(KPim6Akonadi REQUIRED)
find_package(KPim6AkonadiMime REQUIRED)
find_package(KPim6Mime REQUIRED)
find_package(KPim6AkonadiSearch REQUIRED)

add_executable(akpim main.cpp)
target_link_libraries(akpim PRIVATE
    Qt6::Core
    KPim6::AkonadiCore
    KPim6::AkonadiMime
    KPim6::Mime
    KPim6::AkonadiSearchPIM
)
