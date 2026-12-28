cmake_minimum_required(VERSION 3.22)
# cmake_policy(SET CMP0076 OLD)

set(FLAMESHOT_VERSION 1.0.0)

# SparkShot project releases
set(GIT_API_URL "https://api.github.com/repos/EBG-bg/sparkshot/releases/latest")

project(
  sparkshot
  VERSION ${FLAMESHOT_VERSION}
  LANGUAGES CXX)
set(PROJECT_NAME_CAPITALIZED "SparkShot")

include(FetchContent)
#Must be set before fetching external content!
#QT_DEFAULT_MAJOR_VERSION used by QHotkey
set(QT_DEFAULT_MAJOR_VERSION 6 CACHE STRING "")
#QT_VERSION_MAJOR used by Flameshot and QtColorWidgets
set(QT_VERSION_MAJOR 6 CACHE STRING "")
#BUILD_SHARED_LIBS used by QHotkey and QtColorWidgets
option(BUILD_SHARED_LIBS OFF)
#QHOTKEY_INSTALL used by QHotkey; must be disabled on Windows
if(WIN32)
set(QHOTKEY_INSTALL OFF CACHE BOOL "qHotkey install")
endif()

#Needed due to linker error with QtColorWidget
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Control Flow Guard. Both flags are required: /guard:cf instruments the code,
# /GUARD:CF marks the image. Above add_subdirectory() so vendored targets get it too.
if(MSVC)
  add_compile_options(/guard:cf)
  add_link_options(/GUARD:CF)
endif()

# Dependency can be fetched via flatpak builder
if(EXISTS "${CMAKE_SOURCE_DIR}/external/Qt-Color-Widgets/CMakeLists.txt")
  add_subdirectory("${CMAKE_SOURCE_DIR}/external/Qt-Color-Widgets" EXCLUDE_FROM_ALL)
else()
  FetchContent_Declare(
    qtColorWidgets
    GIT_REPOSITORY https://gitlab.com/mattbas/Qt-Color-Widgets.git
    GIT_TAG 5d52e907e50dc88cf969b41cea44665ff6c475b1
  )
  #Workaround for duplicate GUID in windows WIX installer
  if(WIN32)
    FetchContent_GetProperties(qtColorWidgets)
    if(NOT qtcolorwidgets_POPULATED)
      FetchContent_Populate(qtColorWidgets)
      add_subdirectory(${qtcolorwidgets_SOURCE_DIR} ${qtcolorwidgets_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
  else()
    FetchContent_MakeAvailable(qtColorWidgets)
  endif()
endif()

# This can be read from ${PROJECT_NAME} after project() is called
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum OS X deployment version")
endif()


# Configuration options
set(DEFAULT_USE_PORTABLE_CONFIG FALSE)
if(WIN32)
  set(DEFAULT_USE_PORTABLE_CONFIG TRUE)
  # For Windows RC file.
  add_definitions(-DFLAMESHOT_VERSION_MAJOR=${CMAKE_PROJECT_VERSION_MAJOR})
  add_definitions(-DFLAMESHOT_VERSION_MINOR=${CMAKE_PROJECT_VERSION_MINOR})
  add_definitions(-DFLAMESHOT_VERSION_BUGFIX=${CMAKE_PROJECT_VERSION_PATCH})
  add_definitions(-DFLAMESHOT_VERSION_BUILD=0)
  add_definitions(-DFLAMESHOT_VERSION_STRING="${PROJECT_VERSION}")
elseif(APPLE)
  set(Qt6_DIR "$(brew --prefix qt6)/lib/cmake/Qt6/" CACHE PATH "directory where Qt6Config.cmake exists.")
endif()
set(USE_PORTABLE_CONFIG
  ${DEFAULT_USE_PORTABLE_CONFIG}
  CACHE BOOL "Store config in application folder")
if(USE_PORTABLE_CONFIG)
add_compile_definitions(USE_PORTABLE_CONFIG)
endif()

option(FLAMESHOT_DEBUG_CAPTURE "Enable mode to make debugging easier" OFF)
option(USE_MONOCHROME_ICON "Build using monochrome icon as default" OFF)
option(GENERATE_TS "Regenerate translation source files" OFF)
option(USE_KDSINGLEAPPLICATION "Use KDSingleApplication library" ON)
option(USE_BUNDLED_KDSINGLEAPPLICATION "Use a bundled version of the KDSingleApplication library" ${USE_KDSINGLEAPPLICATION})
option(USE_LAUNCHER_ABSOLUTE_PATH "Use absolute path for the desktop launcher" ON)
option(USE_WAYLAND_CLIPBOARD "USE KF Gui Wayland Clipboard" OFF)
option(DISABLE_UPDATE_CHECKER "Disable check for updates" ON)
option(ENABLE_IMGUR "Enable Imgur Uploader" OFF)

if(ENABLE_IMGUR)
  add_compile_definitions(ENABLE_IMGUR)
endif()

if(DISABLE_UPDATE_CHECKER)
  add_compile_definitions(DISABLE_UPDATE_CHECKER)
endif()

include(cmake/StandardProjectSettings.cmake)

add_library(project_options INTERFACE)
target_compile_features(project_options INTERFACE cxx_std_20)

add_library(project_warnings INTERFACE)

# enable cache system
include(cmake/Cache.cmake)

# standard compiler warnings
include(cmake/CompilerWarnings.cmake)
# set_project_warnings(project_warnings)

# sanitizer options if supported by compiler
include(cmake/Sanitizers.cmake)
enable_sanitizers(project_options)

if(USE_KDSINGLEAPPLICATION)
  if(USE_BUNDLED_KDSINGLEAPPLICATION)
    set(KDSingleApplication_EXAMPLES OFF CACHE BOOL "Don't build the examples")
    set(KDSingleApplication_STATIC ON CACHE BOOL "Build static versions of the libraries")

    # Check if KDSingleApplication is available locally
    if(EXISTS "${CMAKE_SOURCE_DIR}/external/KDSingleApplication/CMakeLists.txt")
      add_subdirectory("${CMAKE_SOURCE_DIR}/external/KDSingleApplication" EXCLUDE_FROM_ALL)
    else()
      FetchContent_Declare(
        kdsingleApplication
        GIT_REPOSITORY https://github.com/KDAB/KDSingleApplication.git
        GIT_TAG v1.2.1
      )
      FetchContent_MakeAvailable(kdsingleApplication)
      if(WIN32)
        # Ship the linked application without the dependency's developer SDK.
        set_property(DIRECTORY "${kdsingleapplication_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)
      endif()
    endif()
  else()
    find_package(KDSingleApplication-qt6 REQUIRED)
  endif()
endif()

# allow for static analysis options (include after kdsingleApplication because
# of potential conflict if ENABLE_QT_DEPRECATION_CHECK is used)
include(cmake/StaticAnalyzers.cmake)

# ToDo: Check if this is used anywhere
option(BUILD_STATIC_LIBS ON)

if(WIN32 OR APPLE)
  if(EXISTS "${CMAKE_SOURCE_DIR}/external/QHotkey/CMakeLists.txt")
    add_subdirectory("${CMAKE_SOURCE_DIR}/external/QHotkey" EXCLUDE_FROM_ALL)
  else()
    FetchContent_Declare(
      qHotKey
      GIT_REPOSITORY https://github.com/flameshot-org/QHotkey
      GIT_TAG d7063877c14d5ae2b489dc70bbe02e76a43bf38b
    )
    FetchContent_MakeAvailable(QHotKey)
  endif()
endif()

if(WIN32)
  # Let the deployment step know whether the CRT DLLs are shipped app-local.
  include(InstallRequiredSystemLibraries)
endif()

add_subdirectory(src)

# CPack
set(CPACK_PACKAGE_VENDOR "SparkShot contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A lightweight screenshot and annotation tool.")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/EBG-bg/sparkshot")
set(CPACK_PACKAGE_CONTACT "SparkShot contributors")
set(CPACK_PACKAGE_ICON "${CMAKE_SOURCE_DIR}/data/img/app/org.flameshot.Flameshot.svg") # TODO: Can any generator make
# use of this?
set(CPACK_PACKAGE_DESCRIPTION_FILE "${CMAKE_SOURCE_DIR}/README.md") # TODO: Where is this used? Do we need a better
# source?

if(WIN32)
  if(USE_PORTABLE_CONFIG)
    set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-win64")
    set(CPACK_GENERATOR ZIP)

  else()
    set(CPACK_GENERATOR WIX ZIP)
    set(CPACK_MONOLITHIC_INSTALL ON)
    set(CPACK_WIX_UI_REF "WixUI_InstallDir")
    set(CPACK_PACKAGE_NAME "${PROJECT_NAME_CAPITALIZED}")
    set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME_CAPITALIZED}-${PROJECT_VERSION}-win64")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "${PROJECT_NAME_CAPITALIZED}")
    set(CPACK_PACKAGE_EXECUTABLES ${PROJECT_NAME} "${PROJECT_NAME_CAPITALIZED}")
    set(CPACK_CREATE_DESKTOP_LINKS ${PROJECT_NAME})

    # WIX (Windows .msi installer)
    # 48x48 pixels
    set(CPACK_WIX_PRODUCT_ICON "${CMAKE_SOURCE_DIR}/data/img/app/flameshot.ico")
    set(CPACK_WIX_CULTURES "zh-CN")
    set(CPACK_WIX_PROPERTY_ARPHELPLINK "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_WIX_PROPERTY_ARPURLINFOABOUT "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_WIX_ROOT_FEATURE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY}")
    set(CPACK_WIX_LIGHT_EXTRA_FLAGS "-dcl:high") # set high compression

    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/packaging/win-installer/LICENSE/GPL-3.0.txt")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_SOURCE_DIR}/README.md")

    set(CPACK_WIX_UPGRADE_GUID "5D17B388-D02D-4D1D-A223-D5203EB0F15D")
  endif()
elseif(APPLE)
  set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY 0)
  set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-osx")
  set(CPACK_GENERATOR ZIP)
else()
  set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-linux")
  set(CPACK_GENERATOR TGZ)
  set(CPACK_SOURCE_GENERATOR TGZ)
endif()

include(CPack)
