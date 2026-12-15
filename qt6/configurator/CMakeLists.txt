find_package(LibArchive REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(qtcurve_configurator_sources
  ../config/standalone.cpp
  ../config/qtcurveconfig.cpp
  ../config/imagepropertiesdialog.cpp
  ../config/qtcurveconfig.h
  ../config/imagepropertiesdialog.h
  ../common/common.cpp
  ../common/config_file.cpp
  compat/qt_compat.cpp
  compat/qt_compat.h
  compat/kwinconfig/qtcurvekwinconfig.h
  ../config/qtcurveconfigbase.ui
  ../config/stylepreview.ui
  ../config/imageproperties.ui)

if(QTC_QT6_STYLE_SUPPORT)
  list(APPEND qtcurve_configurator_sources
    ../config/exportthemedialog.cpp
    ../config/exportthemedialog.h)
endif()

add_executable(qtcurve-configurator ${qtcurve_configurator_sources})
target_compile_features(qtcurve-configurator PRIVATE cxx_std_17)
target_include_directories(qtcurve-configurator BEFORE PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/compat"
  "${PROJECT_SOURCE_DIR}/qt6"
  "${PROJECT_SOURCE_DIR}/qt6/config"
  "${PROJECT_SOURCE_DIR}/qt6/common")
set_property(TARGET qtcurve-configurator PROPERTY AUTOUIC_SEARCH_PATHS
  "${PROJECT_SOURCE_DIR}/qt6/config")
target_compile_definitions(qtcurve-configurator PRIVATE
  QTC_QT6_STANDALONE
  QTC_QT6_FULL_STANDALONE
  CONFIG_WRITE
  CONFIG_DIALOG)
target_include_directories(qtcurve-configurator PRIVATE ${LibArchive_INCLUDE_DIRS})
target_link_libraries(qtcurve-configurator PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::DBus
  qtcurve-utils
  ${LibArchive_LIBRARIES})

if(TARGET qtcurve-qt6)
  add_dependencies(qtcurve-configurator qtcurve-qt6)
  add_custom_command(TARGET qtcurve-configurator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
      "$<TARGET_FILE_DIR:qtcurve-configurator>/plugins/styles"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:qtcurve-qt6>"
      "$<TARGET_FILE_DIR:qtcurve-configurator>/plugins/styles/qtcurve.so"
    VERBATIM)
endif()

configure_file("${PROJECT_SOURCE_DIR}/gtk3/generate-theme.py"
  "${CMAKE_CURRENT_BINARY_DIR}/generate-theme.py" COPYONLY)

install(TARGETS qtcurve-configurator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES qtcurve-configurator.desktop
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(PROGRAMS "${PROJECT_SOURCE_DIR}/gtk3/generate-theme.py"
  DESTINATION ${CMAKE_INSTALL_DATADIR}/qtcurve)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/qtcurve-qt6-configurator)

# One command runs source-level option/UI parity checks, GTK generator tests,
# and a headless Qt6 editor round-trip/save smoke test.
add_custom_target(qtcurve-configurator-check
  COMMAND ${Python3_EXECUTABLE}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_full_editor_parity.py"
    --source-root "${PROJECT_SOURCE_DIR}"
  COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/gtk3/test_generate_theme.py"
  COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/gtk3/test_generate_theme_palette.py"
  COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
    "$<TARGET_FILE:qtcurve-configurator>" --self-test
  DEPENDS qtcurve-configurator
  USES_TERMINAL
  VERBATIM)
