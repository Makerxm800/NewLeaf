cmake_minimum_required(VERSION 3.21)
project(NewLeaf VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)

qt_add_executable(NewLeaf WIN32 MACOSX_BUNDLE
    src/main.cpp
)
target_link_libraries(NewLeaf PRIVATE Qt6::Widgets Qt6::Network)
target_compile_definitions(NewLeaf PRIVATE NEWLEAF_VERSION="${PROJECT_VERSION}")
set_target_properties(NewLeaf PROPERTIES OUTPUT_NAME "NewLeaf (Beta)" MACOSX_BUNDLE_BUNDLE_NAME "NewLeaf (Beta)" MACOSX_BUNDLE_GUI_IDENTIFIER "com.makerxm800.newleaf")

