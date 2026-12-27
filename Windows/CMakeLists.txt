cmake_minimum_required(VERSION 3.24)
project(ChurchfrontScreensWindows LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_library(cuescreens-slide-core STATIC ../Sources/CueScreensSlideCore/SlideCore.cpp)
target_compile_features(cuescreens-slide-core PUBLIC cxx_std_17)
target_include_directories(cuescreens-slide-core PUBLIC ../Sources/CueScreensSlideCore/include)

add_library(cuescreens-presentation INTERFACE)
target_include_directories(cuescreens-presentation INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/../Shared/Presentation")
target_link_libraries(cuescreens-presentation INTERFACE cuescreens-slide-core nlohmann_json::nlohmann_json)

include(CTest)
if(BUILD_TESTING)
    add_executable(presentation-tests ../Shared/Presentation/presentation_test.cpp)
    target_compile_features(presentation-tests PRIVATE cxx_std_17)
    target_link_libraries(presentation-tests PRIVATE cuescreens-presentation)
    add_test(NAME presentation-tests COMMAND presentation-tests)
    add_executable(song-provider-tests ../Shared/Presentation/song_provider_test.cpp)
    target_compile_features(song-provider-tests PRIVATE cxx_std_17)
    add_test(NAME song-provider-tests COMMAND song-provider-tests)
endif()

if(WIN32)
    function(configure_windows_target target)
        target_compile_features(${target} PRIVATE cxx_std_17)
        target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX)
        target_link_libraries(${target} PRIVATE cuescreens-presentation comdlg32 gdi32 user32 ole32 windowscodecs msimg32 d2d1 dwrite)
        if(MSVC)
            target_compile_options(${target} PRIVATE /utf-8)
        elseif(MINGW)
            target_link_options(${target} PRIVATE -static)
        endif()
    endfunction()

    add_executable(ChurchfrontScreens WIN32 main.cpp)
    configure_windows_target(ChurchfrontScreens)
    if(BUILD_TESTING)
        add_executable(windows-smoke-test main.cpp)
        configure_windows_target(windows-smoke-test)
        target_compile_definitions(windows-smoke-test PRIVATE CUESCREENS_WINDOW_SMOKE_TEST)
        add_test(NAME windows-smoke-test COMMAND windows-smoke-test)
        set_tests_properties(windows-smoke-test PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            TIMEOUT 30
        )
    endif()
endif()
