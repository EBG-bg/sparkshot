# Build these standalone Qt checks without launching the tray application.
# cmake -S tests -B build/tests -DCMAKE_PREFIX_PATH=<Qt directory>
# cmake --build build/tests --config Release
# ctest --test-dir build/tests -C Release --output-on-failure
cmake_minimum_required(VERSION 3.22)
project(SparkShotWidgetTests LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
enable_testing()

function(add_widget_check target source)
    add_executable(${target} ${target}.cpp ../src/${source})
    target_include_directories(${target} PRIVATE ../src)
    target_link_libraries(${target} PRIVATE Qt6::Widgets)
    target_compile_features(${target} PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /Zc:__cplusplus)
    endif()
endfunction()

function(run_offscreen target name scale)
    add_test(NAME ${name} COMMAND ${target} ${ARGN})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endfunction()

add_widget_check(capturedelays_presets utils/capturedelays.cpp)
run_offscreen(capturedelays_presets capture-delays 1
              "${CMAKE_CURRENT_SOURCE_DIR}/../sparkshot.ini.example")

add_widget_check(scrollstitcher_pixels utils/scrollstitcher.cpp)
run_offscreen(scrollstitcher_pixels scrollstitcher-pixels 1)

add_widget_check(sizeindicator_repaint widgets/capture/sizeindicator.cpp)
add_widget_check(canvasbackup_pixels widgets/capture/canvasbackup.cpp)
foreach(scale IN ITEMS 1 1.25 1.5 1.75 2)
    run_offscreen(sizeindicator_repaint sizeindicator-${scale} ${scale})
    run_offscreen(canvasbackup_pixels canvasbackup-${scale} ${scale})
endforeach()

if(WIN32)
    # The offscreen platform does not discover Windows fonts on its own.
    set_property(TEST scrollstitcher-pixels APPEND PROPERTY ENVIRONMENT
                 "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts")
    add_widget_check(windowscapture_pixels utils/windowscapture.cpp)
    target_link_libraries(windowscapture_pixels PRIVATE gdi32 user32)
    run_offscreen(windowscapture_pixels windowscapture-pixels 1)
endif()
