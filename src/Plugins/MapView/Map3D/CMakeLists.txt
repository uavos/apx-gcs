set(QT_NO_PRIVATE_MODULE_WARNING ON)

# the view draws with the Qt rendering interface (rhi/qrhi.h), a private part of Qt Gui
if(Qt6Core_VERSION VERSION_LESS "6.10.0")
    apx_plugin(DEPENDS lib.ApxGcs QT Quick Positioning Network Concurrent)
    target_link_libraries(${MODULE} PRIVATE Qt6::GuiPrivate)
else()
    apx_plugin(DEPENDS lib.ApxGcs QT Quick GuiPrivate Positioning Network Concurrent)
endif()

find_package(Qt6 COMPONENTS ShaderTools REQUIRED)
qt6_add_shaders(
    ${MODULE} "map3d_shaders"
    PREFIX "/Map3D"
    FILES
        "shaders/terrain.vert"
        "shaders/terrain.frag"
        "shaders/sky.vert"
        "shaders/sky.frag"
        "shaders/line.vert"
        "shaders/line.frag"
        "shaders/mesh.vert"
        "shaders/mesh.frag"
)
