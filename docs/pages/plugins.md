---
icon: fas fa-plug
---

# Plugin System

## Overview

The APX GCS uses a flexible plugin architecture that allows extending functionality without modifying core code. This modular approach enables developers to add new features, communication protocols, or UI components while maintaining system stability.

## Plugin Types

### Communication Plugins

Handle different connection types to UAVs:

- Serial communication plugins
- TCP/IP connection plugins  
- UDP network plugins
- Custom protocol implementations

### Data Processing Plugins

Process telemetry and sensor data:

- Data filtering and smoothing
- Protocol conversion
- Data validation
- Statistical analysis

### UI Plugins

Extend user interface capabilities:

- New visualization components
- Custom control panels
- Data display widgets
- Navigation tools

### Mission Plugins  

Handle mission planning and execution:

- Waypoint management
- Mission import/export
- Flight plan optimization
- Safety checks

## Plugin Structure

Each plugin follows a consistent structure:

```
Plugins/
├── MyPlugin/
│   ├── CMakeLists.txt
│   ├── myplugin.cpp
│   ├── myplugin.h
│   ├── qml/
│   │   └── MyPlugin.qml
│   └── resources/
│       └── plugin.json
```

### Plugin Manifest (plugin.json)

```json
{
    "name": "MyPlugin",
    "version": "1.0.0",
    "description": "Description of what this plugin does",
    "author": "Your Name",
    "license": "MIT",
    "type": "communication",
    "dependencies": {
        "apx-gcs": ">=11.0.0"
    }
}
```

## Plugin Registration

Plugins are automatically discovered and registered at application startup:

1. **CMake Integration**: Plugins are added via `add_subdirectory()` in CMakeLists.txt
2. **Dynamic Loading**: Plugins are loaded at runtime using Qt's plugin system  
3. **Dependency Resolution**: Required dependencies are checked automatically
4. **Version Compatibility**: Plugin compatibility is verified

## Development Guidelines

### Creating a New Plugin

1. Create plugin directory structure
2. Implement plugin interface in C++
3. Add QML UI components if needed
4. Register plugin in CMakeLists.txt
5. Test plugin functionality

### Plugin Interface

Plugins must implement the `ApxPlugin` interface:

```cpp
class ApxPlugin : public QObject
{
    Q_OBJECT
public:
    virtual QString name() const = 0;
    virtual QString version() const = 0;
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
};
```

### Best Practices

- Keep plugins focused on single responsibilities
- Follow naming conventions consistently
- Provide proper error handling
- Include comprehensive documentation
- Test plugin in isolation before integration

## Plugin Management

The system provides runtime management capabilities:

- Enable/disable plugins
- Plugin version checking
- Dependency resolution
- Error reporting and recovery

## Main Layout from a Plugin

A plugin can replace the main layout of the application with its own QML file. While it is
loaded, the plugin sets the URL of the layout file kept in its resources:

```qml
AppPlugin {
    Component.onCompleted: ui.mainLayout = "qrc:/<Name>/<Layout>.qml"
}
```

Plugins are loaded before the main window is built, so the application loads this file instead
of the built-in `GroundControl.qml`. The layout is chosen once at startup: a plugin enabled or
disabled in preferences takes effect after a restart. The `-c` command line option and the
override file `<Documents>/UAVOS/Plugins/main/GroundControl.qml` go first.

The layout file must provide what plugins and stock controls expect from the main layout
(`ui.main` and `groundControl`): `add(item, layout, index)`, `itemVisible(name)`, `hiddenItems`,
`controlPages`, `addControlPage(page)`, `maximized`, `toggleState()` and `checklistAuto`; the
root item must have `id: groundControl`. See the built-in `GroundControl.qml` for the reference.
