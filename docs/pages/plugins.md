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

## Third Party Plugins from GitHub

Plugins can be installed directly from a GitHub repository without rebuilding the
application. Each repository gets a folder in the user plugins folder:

```
<Documents>/UAVOS/Plugins/github/<repo>/<Name>.so       plugin library for this platform
<Documents>/UAVOS/Plugins/github/<repo>/<repo>.json     installed release info (url, package, tag, asset, digest, library)
```

The repository keeps the plugin sources (C++ or QML) and publishes the plugin as a
[GitHub Packages](https://docs.github.com/en/packages) container package
`ghcr.io/<owner>/<repo>`. The package must be public (the GCS reads it anonymously); its
visibility does not depend on the repository, so the repository itself may be private.
A package version is an OCI artifact with the plugin library built for every platform as a
zip archive named `<Name>-<os>-<arch>.zip` (`linux-x86_64`, `macos-universal`, `macos-arm64`)
with `<Name>.so|dylib` inside; the GCS unpacks it into the repository folder and verifies the
sha256 digest of the downloaded file. Such a version is pushed with [ORAS](https://oras.land):

```
oras push ghcr.io/<owner>/<repo>:v11.2.32.1 <Name>-linux-x86_64.zip <Name>-macos-universal.zip
```

See the [EMIP](https://github.com/Alexandr-one/emip) repository for the build script and the
GitHub workflow: the plugin folder is copied into `src/Plugins/Tools` of the GCS tree and built
with the regular `apx_plugin()` cmake function, so the same setup works for C++ and QML plugins.

The library links against the GCS libraries, so every plugin build is made for one GCS
version: the package version tag is the GCS version plus the plugin build number, `v11.2.32.1`
is the first build for GCS 11.2.32 and `v11.2.32.2` the next one. The GCS loads an installed
plugin only when the version in `<repo>.json` matches its own (the first three numbers); a plugin
built for another version is reported in the console as disabled and is not loaded.

To install a plugin open `Preferences / Application / Plugins / GitHub plugins / Install
plugin`, enter the repository URL (`https://github.com/<owner>/<repo>`, or the package
`ghcr.io/<owner>/<repo>`) and press `Install`; the new entry appears in the list with the
download progress. The GCS reads the package versions, takes the latest one made for its
version with an archive for its platform and downloads it. Checks: the repository folder must
not exist in `Plugins/github`, a package version for the GCS version with an archive for the
platform must exist, no plugin with the same name may be loaded already. The plugin is loaded
immediately and behaves like the other user plugins: it gets a switch in
`Preferences / Application / Plugins` and is skipped on the next start when switched off.

Updates work like the application updates: `Check for updates` (also run automatically a few
seconds after start) asks every installed repository for its package versions. With `Auto` on
every version that can be installed is installed right away; with `Auto` off the `Updates` list
is opened instead and the user picks what to install. Per plugin the list shows one of:

* `Update available: <tag>` - a newer build for the running GCS version, click to install;
* `Not compatible with version <gcs>, reinstall <tag>` - the installed plugin is built for
  another GCS version (older or newer), click to install the latest build for this version;
* `Not available for version <gcs>` - the package has no version for this GCS version, the
  plugin stays disabled.

Installed repositories are listed in the same menu with their version tag and status;
`Update` in the entry installs the same version as the list and is disabled when the installed
build is the latest one for this version, `Remove` deletes the folder. A restart is needed to
reload a plugin that is already running; a plugin disabled by the version check is loaded right
after the install.
