cmake_minimum_required(VERSION 3.21)

project(KeybindInspector
    VERSION 0.1.0
    DESCRIPTION "Skyrim SE/AE keybind conflict inspector SKSE plugin & core library"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

option(KEYBIND_INSPECTOR_BUILD_PLUGIN "Build SKSE plugin DLL (Windows + CommonLibSSE-NG)" ${WIN32})
option(KEYBIND_INSPECTOR_BUILD_TESTS "Build keybind-core CTest executables" ${BUILD_TESTING})

set(KEYBIND_CORE_HEADERS
    include/KeybindInspectorAPI.h
    core/keybind/KeybindModels.h
    core/keybind/KeyCode.h
    core/keybind/ConflictAnalyzer.h
    core/keybind/FreeKeyFinder.h
    core/keybind/scanners/ScannerCommon.h
    core/keybind/scanners/SimpleJson.h
    core/keybind/scanners/SimpleIni.h
    core/keybind/scanners/McmHelperScanner.h
    core/keybind/scanners/SmfConfigScanner.h
    core/keybind/scanners/KnownModProfileScanner.h
    core/keybind/scanners/GenericConfigScanner.h
    core/keybind/scanners/PassiveScanCoordinator.h
    core/keybind/runtime/KeybindRegistry.h
    core/keybind/ui/InspectorViewModel.h
    core/keybind/export/ReportExporter.h
)

set(KEYBIND_CORE_SOURCES
    core/keybind/KeyCode.cpp
    core/keybind/ConflictAnalyzer.cpp
    core/keybind/FreeKeyFinder.cpp
    core/keybind/scanners/ScannerCommon.cpp
    core/keybind/scanners/SimpleJson.cpp
    core/keybind/scanners/SimpleIni.cpp
    core/keybind/scanners/McmHelperScanner.cpp
    core/keybind/scanners/SmfConfigScanner.cpp
    core/keybind/scanners/KnownModProfileScanner.cpp
    core/keybind/scanners/GenericConfigScanner.cpp
    core/keybind/scanners/PassiveScanCoordinator.cpp
    core/keybind/runtime/KeybindRegistry.cpp
    core/keybind/ui/InspectorViewModel.cpp
    core/keybind/export/ReportExporter.cpp
)

add_library(keybind-core STATIC
    ${KEYBIND_CORE_HEADERS}
    ${KEYBIND_CORE_SOURCES}
)
add_library(KeybindInspector::Core ALIAS keybind-core)

target_compile_features(keybind-core PUBLIC cxx_std_23)
target_include_directories(keybind-core
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>
)
if(MSVC)
    target_compile_options(keybind-core PRIVATE /W4 /utf-8)
else()
    target_compile_options(keybind-core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(KEYBIND_INSPECTOR_BUILD_PLUGIN)
    find_package(CommonLibSSE CONFIG REQUIRED)
    find_package(nlohmann_json CONFIG REQUIRED)

    set(PLUGIN_HEADERS
        include/KeybindInspectorAPI.h
        include/SKSEMenuFramework.h
        src/pch.h
        src/api/MessagingApiServer.h
        src/runtime/ClassicMcmScanner.h
        src/runtime/ControlMapScanner.h
        src/runtime/McmHelperRuntimeResolver.h
        src/runtime/PapyrusKeyHook.h
        src/ui/SmfInspectorPage.h
    )
    set(PLUGIN_SOURCES
        src/main.cpp
        src/api/MessagingApiServer.cpp
        src/runtime/ClassicMcmScanner.cpp
        src/runtime/ControlMapScanner.cpp
        src/runtime/McmHelperRuntimeResolver.cpp
        src/runtime/PapyrusKeyHook.cpp
        src/ui/SmfInspectorPage.cpp
    )

    add_commonlibsse_plugin(${PROJECT_NAME}
        USE_ADDRESS_LIBRARY
        SOURCES ${PLUGIN_HEADERS} ${PLUGIN_SOURCES}
    )
    add_library("${PROJECT_NAME}::${PROJECT_NAME}" ALIAS "${PROJECT_NAME}")

    target_compile_definitions(${PROJECT_NAME} PRIVATE
        KEYBIND_INSPECTOR_VERSION="${PROJECT_VERSION}"
    )
    target_include_directories(${PROJECT_NAME}
        PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>
    )
    target_link_libraries(${PROJECT_NAME}
        PRIVATE
        KeybindInspector::Core
        nlohmann_json::nlohmann_json
    )
    if(MSVC)
        target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
    endif()
    target_precompile_headers(${PROJECT_NAME} PRIVATE src/pch.h)

    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/KeybindInspector"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/known_mod_profiles.json"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/KeybindInspector/known_mod_profiles.json"
        COMMENT "Copying KeybindInspector runtime resources"
    )
endif()

if(KEYBIND_INSPECTOR_BUILD_TESTS)
    function(add_keybind_core_test TEST_NAME TEST_SOURCE)
        add_executable(${TEST_NAME} ${TEST_SOURCE})
        target_link_libraries(${TEST_NAME} PRIVATE KeybindInspector::Core)
        target_compile_definitions(${TEST_NAME} PRIVATE
            KEYBIND_INSPECTOR_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        )
        if(MSVC)
            target_compile_options(${TEST_NAME} PRIVATE /W4 /utf-8)
        else()
            target_compile_options(${TEST_NAME} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endfunction()

    add_keybind_core_test(KeyCodeTests tests/core/KeyCodeTests.cpp)
    add_keybind_core_test(ConflictAnalyzerTests tests/core/ConflictAnalyzerTests.cpp)
    add_keybind_core_test(FreeKeyFinderTests tests/core/FreeKeyFinderTests.cpp)
    add_keybind_core_test(ApiContractTests tests/core/ApiContractTests.cpp)
    add_keybind_core_test(McmHelperScannerTests tests/core/McmHelperScannerTests.cpp)
    add_keybind_core_test(SmfAndProfileScannerTests tests/core/SmfAndProfileScannerTests.cpp)
    add_keybind_core_test(GenericConfigScannerTests tests/core/GenericConfigScannerTests.cpp)
    add_keybind_core_test(PassiveScanCoordinatorTests tests/core/PassiveScanCoordinatorTests.cpp)
    add_keybind_core_test(RuntimeAndApiContractTests tests/core/RuntimeAndApiContractTests.cpp)
    add_keybind_core_test(InspectorViewModelTests tests/core/InspectorViewModelTests.cpp)
    add_keybind_core_test(ReportExporterTests tests/core/ReportExporterTests.cpp)
endif()
