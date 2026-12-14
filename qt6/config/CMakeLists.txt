option(QTC_QT6_ENABLE_KF6_CONFIGURATOR
  "Build the full QtCurve configuration UI as a standalone KF6 application." ${QTC_QT6_ENABLE_KDE})

if(NOT QTC_QT6_ENABLE_KDE AND NOT QTC_QT6_ENABLE_KF6_CONFIGURATOR)
  return()
endif()

if(QTC_QT6_ENABLE_KF6_CONFIGURATOR AND NOT QTC_QT6_ENABLE_KDE)
  find_package(ECM 1.2.0 REQUIRED NO_MODULE)
  set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH})
  find_package(KF6 REQUIRED COMPONENTS
    Archive Config ConfigWidgets FrameworkIntegration I18n GuiAddons KIO
    IconThemes WidgetsAddons WindowSystem XmlGui)
  include(KDEInstallDirs)
  include(KDECMakeSettings)
  include(KDECompilerSettings)
  add_definitions(-DQTC_QT6_ENABLE_KDE)
endif()

set(kstyle_qtcurve6_config_PART_SRCS
  qtcurveconfig.cpp
  imagepropertiesdialog.cpp
  ../common/common.cpp
  ../common/config_file.cpp
  ../common/kf5_utils.cpp
  ../kwinconfig/qtcurvekwinconfig.cpp
  ../kwin/qtcurveconfig.cpp
  ../kwin/qtcurveshadowconfiguration.cpp)

set(kstyle_qtcurve6_config_export_SRCS
  exportthemedialog.cpp)

set(kstyle_qtcurve6_config_PART_HDRS
  qtcurveconfig.h
  imagepropertiesdialog.h)

set(kstyle_qtcurve6_config_export_HDRS
  exportthemedialog.h)

set(kstyle_qtcurve6_config_UIS
  qtcurveconfigbase.ui
  stylepreview.ui
  imageproperties.ui
  ../kwinconfig/qtcurvekwinconfigwidget.ui)

if(QTC_QT6_STYLE_SUPPORT)
  set(kstyle_qtcurve6_config_PART_SRCS
    ${kstyle_qtcurve6_config_PART_SRCS}
    ${kstyle_qtcurve6_config_export_SRCS})
endif()

translate_add_sources(
  ${kstyle_qtcurve6_config_PART_SRCS}
  ${kstyle_qtcurve6_config_export_SRCS}
  ${kstyle_qtcurve6_config_PART_HDRS}
  ${kstyle_qtcurve6_config_export_HDRS}
  ${kstyle_qtcurve6_config_UIS})

add_definitions(-DCONFIG_WRITE -DCONFIG_DIALOG)

include_directories("${CMAKE_CURRENT_BINARY_DIR}")

ki18n_wrap_ui(kstyle_qtcurve6_config_PART_SRCS ${kstyle_qtcurve6_config_UIS})

add_library(kstyle_qtcurve6_config MODULE ${kstyle_qtcurve6_config_PART_SRCS})

target_link_libraries(kstyle_qtcurve6_config Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
target_link_libraries(kstyle_qtcurve6_config
  KF6::Archive
  KF6::ConfigCore
  KF6::ConfigWidgets
  KF6::I18n
  KF6::GuiAddons
  KF6::IconThemes
  KF6::KIOWidgets
  KF6::WidgetsAddons
  KF6::XmlGui
  KF6::Style
  KF6::WindowSystem)
target_link_libraries(kstyle_qtcurve6_config qtcurve-utils)

install(TARGETS kstyle_qtcurve6_config DESTINATION ${_Qt6_PLUGIN_INSTALL_DIR})
install(FILES QtCurveui.rc  DESTINATION ${KDE_INSTALL_KXMLGUIDIR}/QtCurve)

if(QTC_QT6_ENABLE_KF6_CONFIGURATOR)
  # The upstream configuration UI is hosted by a Qt launcher. Its editor
  # module uses KF6, while the independent Qt6 configurator remains KF-free.
  add_executable(qtcurve-configurator-kf6 standalone.cpp)
  target_link_libraries(qtcurve-configurator-kf6 PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
  add_dependencies(qtcurve-configurator-kf6 kstyle_qtcurve6_config)
  add_dependencies(qtcurve-configurator-kf6 qtcurve-qt6)
  add_custom_command(TARGET qtcurve-configurator-kf6 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:kstyle_qtcurve6_config>"
      "$<TARGET_FILE_DIR:qtcurve-configurator-kf6>/kstyle_qtcurve6_config.so"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:qtcurve-configurator-kf6>/plugins/styles"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:qtcurve-qt6>" "$<TARGET_FILE_DIR:qtcurve-configurator-kf6>/plugins/styles/qtcurve.so"
    VERBATIM)
  configure_file(QtCurveui.rc
    "${CMAKE_CURRENT_BINARY_DIR}/preview-data/kxmlgui6/QtCurve/QtCurveui.rc" COPYONLY)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/../../gtk3/generate-theme.py"
    "${CMAKE_CURRENT_BINARY_DIR}/generate-theme.py" COPYONLY)
  install(TARGETS qtcurve-configurator-kf6 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES qtcurve-configurator-kf6.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()
