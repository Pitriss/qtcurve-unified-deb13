find_program(QTC_PYTHON3_EXECUTABLE NAMES python3 REQUIRED)

add_executable(qtcurve-configurator main.cpp)
target_compile_features(qtcurve-configurator PRIVATE cxx_std_17)
target_link_libraries(qtcurve-configurator PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_definitions(qtcurve-configurator PRIVATE
  QTC_PYTHON3_PATH=\"${QTC_PYTHON3_EXECUTABLE}\"
  QTC_GTK_GENERATOR_SOURCE_PATH=\"${PROJECT_SOURCE_DIR}/gtk3/generate-theme.py\")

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

install(TARGETS qtcurve-configurator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES qtcurve-configurator.desktop
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
if(EXISTS "${PROJECT_SOURCE_DIR}/gtk3/generate-theme.py")
  install(PROGRAMS "${PROJECT_SOURCE_DIR}/gtk3/generate-theme.py"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/qtcurve)
endif()
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/qtcurve-configurator)
