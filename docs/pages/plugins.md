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

## Third Party Plugins from GitHub

Plugins can be installed directly from a GitHub repository without rebuilding the
application. Each repository gets a folder in the user plugins folder:

```
<Documents>/UAVOS/Plugins/github/<repo>/<Name>.so       plugin library for this platform
<Documents>/UAVOS/Plugins/github/<repo>/<repo>.json     installed release info (url, package, tag, asset, digest, library, account)
```

The repository keeps the plugin sources (C++ or QML) and publishes the plugin as a
[GitHub Packages](https://docs.github.com/en/packages) container package
`ghcr.io/<owner>/<repo>`. The package visibility does not depend on the repository:

* a public package is read anonymously, also when the repository itself is private;
* a private package is read with a GitHub user name and an access token given by the package
  owner (a personal access token with the `read:packages` scope). Enter `User` and `Token`
  together with the repository on the `Install plugin` page. When the package is installed they
  are kept for this repository only and used for its update checks and downloads, so plugins
  of different owners keep different tokens. They can be changed later in the entry of the
  installed repository (section `Account`) and are deleted when the repository is removed.

  The account is kept in the keychain of the system only (macOS Keychain; Linux Secret Service,
  shown by `Passwords and Keys`), as the record `plugins/github/<repo>` of `APX Ground Control`
  with the value `<user>:<token>`. Nothing of it is written to the application settings or to
  any other file. Where the system has no keychain the account is not kept: it works until the
  application exits and has to be entered again in the repository entry after a restart.

  The release info `<repo>.json` only tells that the repository has an account (`"account": true`).
  The keychain is not read, written or cleared for a repository without this mark, so a public
  package never touches the keychain. When the file is deleted or the mark is lost, the account
  is to be entered again.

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

### Messages

Every message starts with the repository it is about. A failure tells what has failed
(`Install failed`, `Check for updates failed`, `Update failed`), the reason, and what to do.
The reason of the last failure is also shown in the entry of the plugin until the next success.

| Reason in the message | What it means | What to do |
|---|---|---|
| `package ... is not found or is private, and no access token is set for it` | the package can't be read anonymously: its address is wrong, or it is private and there is no token | check the address; for a private package enter `User` and `Token` (Install plugin page, or section `Account` of the installed plugin) |
| `... and its access token is rejected by GitHub (wrong, expired or revoked)` | GitHub does not accept the token | enter the right token, or ask the owner of the package for a new one |
| `... or its access token gives no access to it` | the token is valid, but not for this package: no `read:packages` scope, no access to the package, or a wrong address | check the address and the token |
| `the access token ... is rejected by GitHub ..., going on without it` (warning) | a public package is read although its token is not accepted | replace or delete the token |
| `no connection to ...` | the server did not answer: no network, a proxy or a firewall | check the internet connection |
| `... has answered: ... (HTTP ...)` | the registry has refused the request for another reason (for example too many requests) | try again later |
| `has no version for the application version ... on this platform` / `Not available for version ...` | the owner has not published a build for this GCS version or this platform | wait for the build or ask the owner |
| `Not compatible with version ..., reinstall ...` | the installed plugin is built for another GCS version | install the offered build (`Update`) |
| `Plugin disabled: ... (requires release ...)` | the same, reported on start: the plugin is not loaded | update the plugin |
| `the downloaded file is damaged (checksum mismatch)`, `the downloaded file is empty` | the download is broken | try again |
| `the archive ... is refused`, `can't unpack the archive`, `no plugin library in the archive` | the published archive is not a valid plugin archive | report to the owner of the plugin |
| `the plugin ... is already installed from another source` | a plugin with the same name is bundled or installed from another repository | remove the other one first |
| `can't create the folder`, `can't write the file` | no rights or no space in the user plugins folder | check the folder |
| `... is already installed, remove it to install again` | the repository folder exists | remove the plugin first |
| `Restart the application to ...` | a loaded plugin can't be unloaded or replaced while running | restart |
| `System keychain is not available, secrets are not kept` / `Secret is not saved ...` | there is no keychain service, the token is known until exit only | start the keychain service of the system; enter the token after every start meanwhile |

