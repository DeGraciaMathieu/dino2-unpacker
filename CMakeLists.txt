cmake_minimum_required(VERSION 3.5)
project(dino2-unpacker)

file(GLOB dino2-unpacker_SRC
    "*.h"
    "*.cpp"
    "archive/*.h"
    "archive/*.cpp"
    "model/*.h"
    "model/*.cpp"
    "stage/*.h"
    "stage/*.cpp"
    "converter/*.h"
    "converter/*.cpp"
    "unpacker/*.h"
    "unpacker/*.cpp"
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED Gui Core)

# Everything except main() lives in a library, so that the tests can link it.
list(FILTER dino2-unpacker_SRC EXCLUDE REGEX "/main\\.cpp$")
add_library(${PROJECT_NAME}-core STATIC ${dino2-unpacker_SRC})
target_include_directories(${PROJECT_NAME}-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${PROJECT_NAME}-core PUBLIC Qt6::Gui)

add_executable(${PROJECT_NAME} main.cpp)
target_link_libraries(${PROJECT_NAME} ${PROJECT_NAME}-core)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
