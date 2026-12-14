set(CMAKE_AUTOMOC True)
set(CMAKE_AUTOUIC True)

include(CMakePrintHelpers)

if(QTC_QT6_ENABLE_QTQUICK2)
  set(QTC_QT6_MODULES Core Gui Widgets Svg Quick DBus)
else()
  set(QTC_QT6_MODULES Core Gui Widgets Svg DBus)
endif()
if(QTC_QT6_ENABLE_KDE)
  list(APPEND QTC_QT6_MODULES PrintSupport)
endif()

add_definitions(-DQTC_UTILS_QT6 -DQTC_UTILS_QT)

set(QTC_QT6_ENABLE_KWIN Off)

find_package(Qt6 REQUIRED COMPONENTS ${QTC_QT6_MODULES})

# Debian 13 ships Qt 6.8 private headers in qt6-base-private-dev, but does not
# ship the Qt6GuiPrivate/Qt6WidgetsPrivate CMake component packages. QtCurve
# only needs their versioned include directories; mirror the Qt5 build, which
# uses private include paths without linking separate private targets.
find_path(QTC_QT6_CORE_PRIVATE_INCLUDE_DIR
  NAMES private/qobject_p.h
  HINTS ${Qt6Core_INCLUDE_DIRS}
  PATH_SUFFIXES "${Qt6Core_VERSION}/QtCore")
if(NOT QTC_QT6_CORE_PRIVATE_INCLUDE_DIR)
  message(FATAL_ERROR
    "Qt6 Core private headers were not found. Install qt6-base-private-dev.")
endif()

find_path(QTC_QT6_GUI_PRIVATE_INCLUDE_DIR
  NAMES private/qhighdpiscaling_p.h
  HINTS ${Qt6Gui_INCLUDE_DIRS}
  PATH_SUFFIXES "${Qt6Core_VERSION}/QtGui")
if(NOT QTC_QT6_GUI_PRIVATE_INCLUDE_DIR)
  message(FATAL_ERROR
    "Qt6 GUI private headers were not found. Install qt6-base-private-dev.")
endif()

find_path(QTC_QT6_WIDGETS_PRIVATE_INCLUDE_DIR
  NAMES private/qwidget_p.h
  HINTS ${Qt6Widgets_INCLUDE_DIRS}
  PATH_SUFFIXES "${Qt6Core_VERSION}/QtWidgets")
if(NOT QTC_QT6_WIDGETS_PRIVATE_INCLUDE_DIR)
  message(FATAL_ERROR
    "Qt6 Widgets private headers were not found. Install qt6-base-private-dev.")
endif()

get_filename_component(QTC_QT6_CORE_PRIVATE_INCLUDE_ROOT
  "${QTC_QT6_CORE_PRIVATE_INCLUDE_DIR}" DIRECTORY)
get_filename_component(QTC_QT6_GUI_PRIVATE_INCLUDE_ROOT
  "${QTC_QT6_GUI_PRIVATE_INCLUDE_DIR}" DIRECTORY)
get_filename_component(QTC_QT6_WIDGETS_PRIVATE_INCLUDE_ROOT
  "${QTC_QT6_WIDGETS_PRIVATE_INCLUDE_DIR}" DIRECTORY)

# QtCurve and Qt's qtx11extras_p.h use both <private/...> and
# <QtGui/private/...>/<QtCore/private/...> include forms. Provide the
# versioned module roots as well as the module-private directories.
set(Qt6Gui_PRIVATE_INCLUDE_DIRS
  "${QTC_QT6_GUI_PRIVATE_INCLUDE_ROOT};${QTC_QT6_GUI_PRIVATE_INCLUDE_DIR};${QTC_QT6_CORE_PRIVATE_INCLUDE_ROOT};${QTC_QT6_CORE_PRIVATE_INCLUDE_DIR}")
set(Qt6Widgets_PRIVATE_INCLUDE_DIRS
  "${QTC_QT6_WIDGETS_PRIVATE_INCLUDE_ROOT};${QTC_QT6_WIDGETS_PRIVATE_INCLUDE_DIR};${QTC_QT6_GUI_PRIVATE_INCLUDE_ROOT};${QTC_QT6_GUI_PRIVATE_INCLUDE_DIR};${QTC_QT6_CORE_PRIVATE_INCLUDE_ROOT};${QTC_QT6_CORE_PRIVATE_INCLUDE_DIR}")

list(TRANSFORM QTC_QT6_MODULES PREPEND "Qt6::" OUTPUT_VARIABLE QTC_QT6_LINK_LIBS)
foreach(QtModule ${QTC_QT6_OPT_MODULES})
  find_package(Qt6${QtModule})
  if(Qt6${QtModule}_FOUND)
    list(APPEND QTC_QT6_LINK_LIBS "Qt6::${QtModule}")
  endif()
endforeach()

cmake_print_variables(QTC_QT6_MODULES QTC_QT6_LINK_LIBS)

get_target_property(REAL_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
execute_process(COMMAND "${REAL_QMAKE_EXECUTABLE}" -query QT_INSTALL_PLUGINS
  OUTPUT_VARIABLE _Qt6_PLUGIN_INSTALL_DIR
  ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
set(QTCURVE_STYLE_DIR "${_Qt6_PLUGIN_INSTALL_DIR}/styles/")

include_directories(
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_BINARY_DIR}")
add_definitions(-DTRANSLATION_DOMAIN=\"qtcurve\")
configure_file(config-qt6.h.in config-qt6.h @ONLY)

if(QTC_QT6_ENABLE_KDE)
  find_package(ECM 1.2.0 REQUIRED NO_MODULE)
  set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH})

  find_package(KF6 REQUIRED COMPONENTS
    Archive
    Config
    ConfigWidgets
    FrameworkIntegration
    I18n
    GuiAddons
    KIO
    IconThemes
    WidgetsAddons
    WindowSystem
    XmlGui)

  add_definitions(-DQTC_QT6_ENABLE_KDE)
  include(KDEInstallDirs)
  include(KDECMakeSettings)
  include(KDECompilerSettings)
  if(NOT APPLE)
    set(QTC_QT6_ENABLE_KWIN ON)
  endif()
endif()

add_subdirectory(common)
add_subdirectory(config)
if(QTC_QT6_ENABLE_KWIN)
  add_subdirectory(kwin)
  add_subdirectory(kwinconfig)
endif()

option(QTC_QT6_ENABLE_KWIN6 "Build the KWin 6 decoration plugin using KDecoration3." OFF)
if(QTC_QT6_ENABLE_KWIN6)
  find_package(ECM 1.2.0 REQUIRED NO_MODULE)
  list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
  include(KDEInstallDirs)
  # KDecoration3 plugins are discovered below Qt's plugin root. QtCurve
  # already queried that exact path from the Qt6 qmake executable above.
  if(NOT _Qt6_PLUGIN_INSTALL_DIR)
    message(FATAL_ERROR "Cannot determine Qt6 plugin directory for KDecoration3.")
  endif()
  set(KDE_INSTALL_PLUGINDIR "${_Qt6_PLUGIN_INSTALL_DIR}")
  if(NOT KDE_INSTALL_PLUGINDIR)
    message(FATAL_ERROR "KDE_INSTALL_PLUGINDIR is empty; refusing to stage the KWin6 plugin in the source prefix.")
  endif()
  find_package(KDecoration3 REQUIRED)
  find_package(KF6CoreAddons REQUIRED)
  add_subdirectory(kwin6)
endif()

add_subdirectory(style)
option(QTC_QT6_ENABLE_STANDALONE_CONFIGURATOR "Build the KDE-independent Qt6 configurator." ON)
if(QTC_QT6_ENABLE_STANDALONE_CONFIGURATOR)
  add_subdirectory(configurator)
endif()
