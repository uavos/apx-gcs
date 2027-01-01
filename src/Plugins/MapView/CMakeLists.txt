add_subdirectory("Location")
add_subdirectory("MissionPlanner")
add_subdirectory("Sites")
add_subdirectory("KmlOverlay")
add_subdirectory("ElevationMap")
add_subdirectory("Traffic")
add_subdirectory("Weather")

# the 3D map draws with QQuickRhiItem, there since Qt 6.7
if(Qt6Core_VERSION VERSION_GREATER_EQUAL "6.7.0")
    add_subdirectory("Map3D")
else()
    message(STATUS "Map3D plugin is not built: it needs Qt 6.7 or later")
endif()
