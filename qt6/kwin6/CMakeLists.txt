add_library(qtcurve_kwin6 MODULE
    decoration.cpp
    decoration.h
    button.cpp
    button.h
)

target_compile_features(qtcurve_kwin6 PRIVATE cxx_std_17)
if(TARGET qtcurve-qt6)
    add_dependencies(qtcurve_kwin6 qtcurve-qt6)
endif()
target_link_libraries(qtcurve_kwin6
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        KF6::CoreAddons
        KDecoration3::KDecoration
)

set_target_properties(qtcurve_kwin6 PROPERTIES
    OUTPUT_NAME "org.kde.qtcurve"
)

install(TARGETS qtcurve_kwin6
    DESTINATION "${KDE_INSTALL_PLUGINDIR}/${KDECORATION_PLUGIN_DIR}"
)
