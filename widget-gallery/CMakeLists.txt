find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0>=3.24)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4>=4.10)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c
    "import gi; gi.require_version('Gtk', '3.0'); from gi.repository import Gtk"
  RESULT_VARIABLE QTC_GALLERY_GTK3_PYGOBJECT_STATUS
  ERROR_QUIET)
if(NOT QTC_GALLERY_GTK3_PYGOBJECT_STATUS EQUAL 0)
  message(FATAL_ERROR "The GTK3 gallery requires PyGObject with GTK 3 bindings (python3-gi).")
endif()
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c
    "import gi; gi.require_version('Gtk', '4.0'); gi.require_version('Graphene', '1.0'); from gi.repository import Gtk, Graphene"
  RESULT_VARIABLE QTC_GALLERY_GTK4_PYGOBJECT_STATUS
  ERROR_QUIET)
if(NOT QTC_GALLERY_GTK4_PYGOBJECT_STATUS EQUAL 0)
  message(FATAL_ERROR "The GTK4 gallery requires PyGObject with GTK 4 and Graphene bindings (python3-gi).")
endif()

add_executable(qtc-widget-gallery-qt6 qt6-gallery.cpp)
target_compile_features(qtc-widget-gallery-qt6 PRIVATE cxx_std_17)
target_link_libraries(qtc-widget-gallery-qt6 PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

if(TARGET qtcurve-qt6)
  add_dependencies(qtc-widget-gallery-qt6 qtcurve-qt6)
  add_custom_command(TARGET qtc-widget-gallery-qt6 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
      "$<TARGET_FILE_DIR:qtc-widget-gallery-qt6>/plugins/styles"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:qtcurve-qt6>"
      "$<TARGET_FILE_DIR:qtc-widget-gallery-qt6>/plugins/styles/qtcurve.so"
    VERBATIM)
endif()

install(TARGETS qtc-widget-gallery-qt6 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS gtk3-gallery.py gtk4-gallery.py capture-screenshots.sh
  DESTINATION ${CMAKE_INSTALL_DATADIR}/qtcurve/widget-gallery)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/qtcurve-widget-gallery)
