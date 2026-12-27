cmake_minimum_required(VERSION 3.21)
project(SamTV VERSION 1.0.0 LANGUAGES CXX RC)  # the only place that names the product and its version
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
# Error messages contain source paths; keep the folder of the person who builds out of the program.
add_compile_options(-ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)

find_package(Qt6 REQUIRED COMPONENTS Quick Sql Svg Concurrent Network Test)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_library(core STATIC src/Secret.h src/Secret.cpp src/Profiles.h src/Profiles.cpp src/Db.h src/Db.cpp src/ItemModel.h src/ItemModel.cpp
    src/Import.h src/Import.cpp src/Downloads.h src/Downloads.cpp)
target_include_directories(core PUBLIC src)
target_compile_definitions(core PUBLIC APP_NAME="${PROJECT_NAME}" APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(core PUBLIC Qt6::Core Qt6::Sql Qt6::Concurrent Qt6::Network bcrypt crypt32)

qt_add_library(ui STATIC src/App.h src/App.cpp src/Library.h src/Library.cpp src/Player.h src/Player.cpp src/System.h src/System.cpp src/YouTube.h src/YouTube.cpp)
qt_add_qml_module(ui URI TvApp
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/TvApp  # a folder "qml" next to the program would hide Qt's own module QML
    QML_FILES qml/Main.qml qml/ProfileScreen.qml qml/ProfileForm.qml qml/Home.qml qml/Bar.qml qml/Browser.qml qml/Notice.qml qml/Saved.qml
    RESOURCES assets/logo.svg assets/player.lua assets/youtube.js)
target_link_libraries(ui PUBLIC core Qt6::Quick Qt6::Svg ole32)

configure_file(src/app.rc.in app.rc @ONLY)
qt_add_executable(${PROJECT_NAME} WIN32 src/main.cpp ${CMAKE_BINARY_DIR}/app.rc)
target_link_libraries(${PROJECT_NAME} PRIVATE ui uiplugin)

enable_testing()
qt_add_executable(core_test src/core_test.cpp)
target_link_libraries(core_test PRIVATE core)
add_test(NAME core COMMAND core_test)
qt_add_executable(ui_test src/ui_test.cpp)
target_link_libraries(ui_test PRIVATE ui uiplugin Qt6::Test)
add_test(NAME ui COMMAND ui_test)
