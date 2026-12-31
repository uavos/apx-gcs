# [APX Ground Control v11.2.34](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.34) (12/30/26)

> Branch: `main`\
> Date: `12/30/26 17:36:45`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/e37c5dc6e6dcd0c6d8fac2c27d5c9bdc8f9fe74d...a9bfb077481978c7cb939d1e71c4e040c79f0686)

## New Features
* swarm UDP relay to apx.sim on other computers
* built-in flight dynamics app
* multiple SIL instances
* run apx-fdm from the simulator plugin
* swarm bundles relay in simulator plugin
* apx-fdm aircraft model files
* apx-fdm models of S1B and S1C
* aircraft model option in the simulator plugin
* apx-fdm models of FW10 and LR70
* user folder of apx-fdm models in the simulator plugin
* add EMIP engine monitoring instrument plugin
* EMIP panel off by default
* install QML plugins from GitHub
* install plugin libraries .so|dylib from GitHub releases
* GitHub plugin releases per GCS version, update checks like app updates
* GitHub plugin releases per GCS version, update checks like app updates
* install GitHub plugins from zip release archives
* auto update option
* accept package urls for plugin install
* install plugins from GitHub packages
* GitHub packages registry client
* private package accounts
* plugin main layout
* checklists from plugins
* joystick axis reset option

## Bug Fixes
* match datalink UDP clients by address and port
* distinct identity for SIL instances
* stop SIL instances and apx-fdm on exit
* flight dynamics start point on the first launch
* S1C model engine as in the built-in model
* Ats child fact name clash with Fact::units property
* apx-fdm default start point at Seattle-Tacoma
* simulator start point from the LOCAL mission runway only
* keep GitHub plugin entries, single Library row, plain values in instruments model
* commit menu text, plugin test errors
* validate plugin archive before replacing libraries
* follow GitHub releases pagination
* re-enable Install after a rejected plugin repository
* track plugin library path for repository removal
* retry loading an updated plugin that failed to load
* clean up partial files after a failed install
* track pending release checks per repository
* write plugin release info within the install transaction
* reject unsafe plugin archives
* deny takeover of foreign plugins
* drop obsolete bare update libs
* keep repo entry on failed removal
* show updates when last check fails
* register plugins before loading
* verify json file writes
* defer plugin repository removal while plugins are loading
* clear plugin check state when the check is aborted by repository removal
* keep the entry of a removed plugin repository until its plugin is unloaded
* refresh the plugin entry when an update renames the library file
* build after merging main
* keep the host awake during simulation
* menu action error
* keep the keychain untouched for plugins without an account
* remove replaced plugin bundles
* iterate plugin list copy
* hide typed plugin token
* keep plugin control pages
* validate apx-fdm model divisors
* apx-fdm options and node loss
* simulator swarm relay, default model, running state
* FactDelegate missing override
* prevent plugin reload duplicates
* joystick reconnect keeps axes
* telemetry replay restart on seek

## Refactoring
* extract ApxApp library
* move external plugins system to ApxApp
* drop unused releases list request

## Comments

**fix: keep the keychain untouched for plugins without an account**

The release info of a plugin repository marks that it has an account
("account": true). The keychain is read, written and cleared only for
a marked repository, so a public package never asks the keychain.

The user name entered before the token is kept in its field until the
token is entered.

# [APX Ground Control v11.2.33](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.33) (12/07/26)

> Branch: `main`\
> Date: `12/07/26 12:22:22`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/a909c892546711ed26dc6546c0171884c2cdfa0e...d993b74ed85d4dbdf93bc25a7d4796cacdf3543c)

## New Features
* show read only badge in the map
* restore VCP forwarding enable
* edit joystick user configs without connected device
* move Set home and Fix position to nested INS menu
* CloseOnTrigger closes the whole menu, add BackOnTrigger
* show joystick disconnect reason
* application icon for registered file types on Linux
* xplane catapult launcher
* serial console raw record, view updates in portions

## Bug Fixes
* replace SDL2 in joystick plugin with native Linux and macOS backends
* request camera permission for checklist snapshots on macOS
* lite layout fleet and unit menu
* return joystick controls to rest before device removal
* load joystick configs saved with SDL device numbering
* detect joysticks on Linux by udev device class
* restore SDL names of well known game controllers
* open telemetry, config and mission files from the system
* save joystick configs explicitly and show unsaved changes
* commit menu text on action
* register Linux file types
* second window stall on Wayland
* resend confirmed tree value
* mandala tree stale values
* keep bindings of missing controls when saving joystick config
* joystick backend use after free when stopped from a signal handler
* detect joysticks when /dev/input appears later
* validate control numbers of joystick configs
* import legacy XML unit configurations
* import native telemetry files with any case of extension
* pass forwarded file names as a JSON array
* forward files before the shared log is opened
* keep float value precision
* take the focus on button click on all platforms to commit text editors
* read the interface language from the settings group of the language option

## Performance Enhancements
* use shared net module

## Documentation Changes
* joystick configs of SDL HIDAPI controllers are not migrated

## Comments

**checklist: custom step buttons with live conditions**

step.ask buttons and the optional step.form buttons take when(values):
the button is shown only while the condition over the live form values
holds, re-evaluated on every edit. Form buttons replace the stock Apply,
submit the form and reach the handler as the second argument; Enter in
a field no longer bypasses them.

**checklist: operator name on the start page and in the record**

The start is now two pages: the operator enters their full name
(mandatory, the one entered last time is offered again), then answers
the camera question. The name opens the record: it becomes part of the
run folder name, the first line of the run log, the check-started note
in the telemetry file and is shown in the window header.

**checklist: adjacent body images as a slider**

Image lines with nothing in between make one group, shown one at a
time with left/right arrows and a position counter; a blank line keeps
images separate. Every image is centered at its natural size, scaled
down only when wider than the pane.

**checklist: bigger text and panel styling**

The steps list and the step pane become subtle cards on a deeper
background, with larger margins and spacing throughout; every font of
the window is a step larger and the list rows are taller.

**fix: return joystick controls to rest before device removal**

A lost device left its last axis commands in place. Both backends now
report axes at the rest position, buttons released and hats centered
before deviceRemoved, as SDL_PrivateJoystickForceRecentering did.

**fix: load joystick configs saved with SDL device numbering**

Configs were saved with the number of the controller among all
connected controllers. When the exact identity is not found, the config
is looked up by the hardware model id for the first controller of the
model. The saved record is left intact.

**fix: detect joysticks on Linux by udev device class**

The capabilities heuristic was the only detector and rejected devices
without X/Y axes (throttles, pedals, button panels). Read the class
assigned by udev from its database, as SDL did through libudev, and
keep the heuristic as a fallback when udev does not provide the class.

**fix: restore SDL names of well known game controllers**

The device name is a part of the saved config identity. Port
GuessControllerName with the named entries of the SDL controller list,
so the names are the same as with SDL 2.30.8.

**fix: open telemetry, config and mission files from the system**

Files given on the command line or opened in the file manager are
imported by their type. When the application is already running,
the files are passed to it and no second instance is started.

Register file types for Linux (desktop entry, mime types) and add
unit and mission types for macOS.

**fix: save joystick configs explicitly and show unsaved changes**

Edited settings of a config and of a controller are highlighted until
they are saved. The config editor saves by the Save button instead of
saving automatically.

Save on the controller page updates the selected user config, even
when it was made for another device, instead of creating a copy.

A controller without config title is shown by the device name.

**fix: second window stall on Wayland**

A frame drawn into a minimized or covered Qt Quick window waits about a
second with vsync on, and the whole interface waits with it. Seen in a
Wayland session with the application running through XWayland.

# [APX Ground Control v11.2.32](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.32) (11/12/26)

> Branch: `main`\
> Date: `11/12/26 10:06:18`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/c88220237185c805384cdb30d5d61b4c808616de...cb40630870f6ba7747163ce12861e849dd4429c2)

## New Features
* RSSI window and explicit mode per GCS unit
* offline map tiles download
* script controls in editor toolbar
* Highlight mission paths crossing deny geofences
* Visualize Smooth Landing Approach to TA Boundary
* add EMIP engine monitoring instrument plugin
* add lite layout profile for simplified ground control
* hide application updates in lite profile
* lite layout override file

## Bug Fixes
* nodes exchange between GCS
* wait for GCS nodes
* only top GCS downloads nodes
* nodes exchange at protocol level
* nodes exchange on search request
* accept search request from GCS
* keep node download on repeated ident
* elevation map corrections
* limit uncompressed size of GCS nodes data
* save node conf only after dict saved
* resume nodes download after failure
* geo lines bug
* nodes resume and multi-GCS sync
* telemetry recording overlap (closes [`114`](https://github.com/uavos/apx-gcs/issues/114))
* Numbers close menu page on remove [`81`](https://github.com/uavos/apx-gcs/issues/81)
* LOS warning
* plot discrete fields as steps
* Geofence fill opacity
* map vignette shader on Linux
* quazip deprecated QDateTime
* mission active item follows index
* keep user EMIP config intact on parse errors
* native menu bar follows fact visibility and model changes
* restore closing brace of parseConfData lost in merge
* apply serial baud rate before open and fail on error
* track serial port path before open so closePort releases it
* apply serial baud rate change to open port
* default serial baud rate when missing or invalid in config
* copilot review findings
* handle invalid serial baud rate change on open port
* reorder and clean up recommendations in extensions.json
* copilot review findings for serial baud handling

## Refactoring
* register the FP controls page from the EMIP plugin
* hide layout items by name

## Performance Enhancements
* Improve KML Loading Performance and Smooth Map Rendering

## Administration and Chores
* remove EMIP plugin, moved to its own branch
* drop plugin page registration, it belongs to the EMIP plugin

## Comments

**fix: geo lines bug**

Mission fix line geofences loading

**fix: telemetry recording overlap**

telemetry: start new record on stream timestamp rollback

**feat: offline map tiles download**

Map download visible area tiles to cache

**feat: script controls in editor toolbar**

Nodes: script control commands in script editor

**fix: map vignette shader on Linux**

Fix map vignette shader on Linux

# [APX Ground Control v11.2.31](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.31) (10/09/26)

> Branch: `main`\
> Date: `10/09/26 21:20:31`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/42cd53defd470586cc3d3b0ab3b7b3f373544f5a...ba5fc5c023a157a17ee0ec73dfabc6dd11dc73cd)

## New Features
* select unit to track
* map overlay with antenna beam and elevation

## Bug Fixes
* map hover blocked by the elevation layer
* map ruler (hover blocked by the elevation layer)
* udp port receives other multicast groups on the same port
* udp port receives other multicast groups on the same port
* Telemetry load first nodes record

## Comments

**fix: udp port receives other multicast groups on the same port**

DatalinkSocketUdp: drop datagrams addressed to a multicast group other
than the one from the bind= query. A socket bound to 0.0.0.0:<port>
receives datagrams of every group the host has joined on that port, so
two UDP ports with different groups and the same port number each
received both units' telemetry. The datalink forwarded it to the other
port, which sent the unit its own downlink back and the unit reported
a squawk conflict. The removed udp_mcast remote serial port had the same
destination group check.

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>

# [APX Ground Control v11.2.30](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.30) (10/06/26)

> Branch: `main`\
> Date: `10/06/26 11:19:18`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/e8f0fbf55d25acade43656da72b8b1730b98b0df...f2bd5603560f115ba2adc1073fa8470fd55f014e)

## New Features
* show min, max, avg, and std for the selected plot range
* moving average over time window in numbers
* append geofences when importing a geofence-only Mission file
* add .geofence file format to share geofences
* fixpos command in consoel
* Terrain Elevation plugin

## Bug Fixes
* stat visible
* time text
* address battery indicator review comments

## Performance Enhancements
* skip telemetry stats refresh on cursor moves

## Comments

**feat: moving average over time window in numbers**

Numbers: moving average over time window

**feat: fixpos command in consoel**

Add fixpos command

# [APX Ground Control v11.2.29](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.29) (09/19/26)

> Branch: `main`\
> Date: `09/19/26 20:10:30`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/063669d44e0837c5939a04dd84f51902b0d3724b...71d6bf26b5c5f46569556225257989b50aeb5627)

## New Features
* advisory state for numbers items

## Bug Fixes
* enable button after altitude change
* telemetry recorder save enum text as units
* function and warning cache

# [APX Ground Control v11.2.28](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.28) (08/24/26)

> Branch: `main`\
> Date: `08/24/26 09:01:15`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/0319fff9ddf4d7b57d2a97f976dbc40c73954976...7c141298258a3b4385df028b01fff7dc68e20e45)

## New Features
* TCP datalink port feature

## Bug Fixes
* create appimage
* reverse missions
* auto mode connect serial port (linux) and hide ttyS* ports
* out of range crash on conf field update
* joystick config duplication on save

# [APX Ground Control v11.2.27](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.27) (08/14/26)

> Branch: `main`\
> Date: `08/14/26 21:17:54`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/185a3fbd5c20176dac11095733ecd2112f7706f3...c8bdda42638af0713e52e5e32ab543a72f41cea1)

## New Features
* Extended Signals plugin
* EKF status monitor
* add waypoint actions (shot, dshot, tshot))
* reverse waypoints order
* inherit xtrack from previous waypoint
* BLE Datalink Port connection
* Mission Reverse WP order tool
* plugin to display EKF status

## Bug Fixes
* fact shadow value
* extMode save
* console warnings overflow segfault
* node conf text fields format conversions
* datalink udp sockets config
* allow zero node field text
* json numbers conversion for '000' strings
* COBS overhead estimation

## Performance Enhancements
* update qt to 6.11.1 for macos CI
* improve serial port datalink options
* Ubuntu 26.04 LTS upgrade

## Comments

**feat: add waypoint actions**

Merge pull request [`115`](https://github.com/uavos/apx-gcs/issues/115) from uavos/mission

**feat: Mission Reverse WP order tool**

Merge pull request [`117`](https://github.com/uavos/apx-gcs/issues/117) from uavos:mission-edit-tools

**feat: plugin to display EKF status**

Merge pull request [`118`](https://github.com/uavos/apx-gcs/issues/118) from uavos/ekf-plugin

# [APX Ground Control v11.2.26](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.26) (05/30/26)

> Branch: `main`\
> Date: `05/30/26 17:03:55`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/197e987086a590dd1772ae9149c547c14e781f52...e510d6705bbf447bf2e57c7928218420c67293c7)

## Bug Fixes
* telemetry plot filter
* json set zero value

# [APX Ground Control v11.2.25](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.25) (05/28/26)

> Branch: `main`\
> Date: `05/28/26 19:57:48`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b0181148c911e37e906778cc9677cb7b4418f813...743a5d59c8201b1c4ce46edb8a9be55a00c44dec)

## Bug Fixes
* combo box elide mode for short texts
* flight state on takeoff stage 1
* js script helpers inc/dec limits
* flight path distance calculation
* telemetry flight path distance calc errors
* fact reset for incomplete JSON
* send uplink value

# [APX Ground Control v11.2.24](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.24) (04/24/26)

> Branch: `main`\
> Date: `04/24/26 21:49:22`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/0fa879d9da365cf980d2a94f975762a9320c35bc...0ab2b1ca899a129bbb401d27620e64b7fbbdd25b)

Security updates

# [APX Ground Control v11.2.23](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.23) (03/26/26)

> Branch: `main`\
> Date: `03/26/26 18:10:48`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/a9fcef9debf3be602ce195481c1aff70612c99f7...a7e63925c0a9be8429ab2c49c7d88a122635e550)

Security updates

# [APX Ground Control v11.2.22](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.22) (02/09/26)

> Branch: `main`\
> Date: `02/09/26 03:28:05`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/01089cd30b18e877c0561fff8e92a86651b6c80b...f5db2240934f9c2c4857b2ab4a4afe1a642d411e)

## Bug Fixes
* udp multicast via local ports
* agl status
* baud rate for serial port

# [APX Ground Control v11.2.21](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.21) (11/15/25)

> Branch: `main`\
> Date: `11/15/25 23:10:27`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/8a5ca544679bb20e8c64254fa0c53afd098cc1c7...adba74763938b7778dc0ce38b6d94557f69ad6a6)

## New Features
* datalink UDP multicast support
* udp url bind port query

## Bug Fixes
* datalink serial port url handling

# [APX Ground Control v11.2.20](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.20) (11/15/25)

> Branch: `main`\
> Date: `11/15/25 05:45:58`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/dc287e40b5748f7e851d771434eaac959a77a0f5...3cca7b76962e1c0c4073498b51ea80bc7396bfb4)

## New Features
* persistent datalink ports
* datalink ports list reorder

## Bug Fixes
* swarm plugin

## Performance Enhancements
* datalink ports facts

# [APX Ground Control v11.2.19](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.19) (11/05/25)

> Branch: `main`\
> Date: `11/05/25 13:57:13`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/e934377653f608096e1fbf8c9a5a2a127dd620b3...4a248caf68d0716fe5fabbff5e70b20e606817b3)

## New Features
* INS pos error displayed with different colors on GPS fix availability

## Bug Fixes
* remote GCS unit conf update sync
* accept remote GCS bundles silently

# [APX Ground Control v11.2.18](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.18) (11/04/25)

> Branch: `main`\
> Date: `11/04/25 20:28:09`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/acc3a14e67612eef29755d335b647a9c41e7bee5...59c167e17de7c024c87fc3a77455b6d5af3246a5)

## Bug Fixes
* recording uplink from remote gcs
* extend PFD control area limits

# [APX Ground Control v11.2.17](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.17) (10/25/25)

> Branch: `main`\
> Date: `10/25/25 19:12:24`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/70c0d9832d28776b045e2828db7cb29c5321a2da...6072d64ee30e2438905c0edfd9fc1e3183045f90)

## Bug Fixes
* geo bounding rect estimate
* geo colors

# [APX Ground Control v11.2.16](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.16) (10/15/25)

> Branch: `main`\
> Date: `10/15/25 23:44:38`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b31bf7afefaabdf434a37174063c314210ba98ca...c672e81a89ded5c1840cbfe21bc94c37ccccb2af)

## New Features
* geofence map editor
* bind mandala desription to unit title

## Bug Fixes
* fact re-binding behavior (duplicate binds bug)
* older qt versions compatibility

# [APX Ground Control v11.2.15](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.15) (10/15/25)

> Branch: `main`\
> Date: `10/15/25 20:32:29`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b31bf7afefaabdf434a37174063c314210ba98ca...8428977b49a928d9a6e63496273414e4ef1d41a6)

## New Features
* geofence map editor
* bind mandala desription to unit title

## Bug Fixes
* fact re-binding behavior (duplicate binds bug)

# [APX Ground Control v11.2.14](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.14) (10/01/25)

> Branch: `main`\
> Date: `10/01/25 18:13:09`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/681570cfbacd8b5367b58a41dbe939975b5a23fc...2727b927151d1786db08481674dbb1eeee036b4f)

## Bug Fixes
* keyboard shortcuts scope
* default system shortcuts

# [APX Ground Control v11.2.13](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.13) (09/25/25)

> Branch: `main`\
> Date: `09/25/25 08:56:53`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/fe7bd27c5cb7a34e6a2789c3cee0982c8ff34620...163a9dafafb0d7adc70722d4855ae9fae66a9075)

## Bug Fixes
* periodic segfaults on nodes refresh while downloading
* datalink server status

## Performance Enhancements
* macos Qt upgrade to 6.10

# [APX Ground Control v11.2.12](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.12) (09/08/25)

> Branch: `main`\
> Date: `09/08/25 19:35:45`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/17e3ff1a1097603521a9d0090d444ce4c74d212b...20fa297274e90eb7aee82a2ae9ba2dfe97841efb)

## New Features
* pitot heater status indicator on PFD

# [APX Ground Control v11.2.11](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.11) (08/30/25)

> Branch: `main`\
> Date: `08/30/25 19:58:27`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/5a93e083e77da7ff15d2fc7a574946ebd834ab2f...9304a38d203ff155b6a01f4726438d10fb15f461)

## New Features
* Get WASM Script SDK from nodes firmware package

# [APX Ground Control v11.2.10](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.10) (08/08/25)

> Branch: `main`\
> Date: `08/08/25 21:39:32`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/9e0e9a50cd76509ce2e2b5314ea7431dec45de43...a546a361e4892e83481c78385150e72919f262ee)

## Bug Fixes
* flash faulted nodes workaround
* some PFD flags and signs display behavior
* config dirs versioning (closes [`40`](https://github.com/uavos/apx-gcs/issues/40))

# [APX Ground Control v11.2.9](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.9) (06/03/25)

> Branch: `main`\
> Date: `06/03/25 20:29:51`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/2ae583db5d0b915b0185747598dcce0abc08d753...ccbcafb9c2f45e6adf9208b3eb8ca1ec5e9d4d01)

## Bug Fixes
* telemetry decoder xpdr interference
* terminal log model segfault

# [APX Ground Control v11.2.8](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.8) (05/06/25)

> Branch: `main`\
> Date: `05/06/25 16:20:45`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/2013fabfe4e6e37773b6ae4a7fbad4f5b951b130...734448de2fd15a25005f1f56859aa309e4177813)

## New Features
* terminal auto scroll stick timer

## Bug Fixes
* script simultaneous upload (multi GCS) behavior
* enhance directory iteration logic in app updater to fix script compile "no input files" issue

# [APX Ground Control v11.2.7](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.7) (05/05/25)

> Branch: `main`\
> Date: `05/05/25 09:46:41`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/a0e989339d2eb50ab72944322f69f3df119572f8...e6ae059c89011cd6639089e9a3de6179d62f9240)

## New Features
* add functionality to disable local TCP ports on server bind to avoid loops

## Bug Fixes
* telemetry import for fresh gcs install
* config file parsers JSON object data handlers
* telemetry file load discard behavior
* telemetry plot cursor movement
* telemetry plot discrete data handling
* msg model pass through app evt queue
* loading of telemetry files with too many messages (freeze)
* telemetry db modified request to refresh records list (freeze)
* log views and console focus and auto scroll issues
* multi-gcs node params update behavior (closes [`91`](https://github.com/uavos/apx-gcs/issues/91))

## Performance Enhancements
* optimize containers iterators (remove unnecessary data copy)

# [APX Ground Control v11.2.6](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.6) (03/31/25)

> Branch: `main`\
> Date: `03/31/25 18:28:37`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/a7a2221dfe80ef2c8a880bc837489fdb33834c8c...074a7ca48806a9ce5a4695561668233d2a3fb179)

## Bug Fixes
* mac app camera use plist
* mac app camera entitlement
* vmexec call
* teminal key press events parameters injection

# [APX Ground Control v11.2.5](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.5) (03/19/25)

> Branch: `main`\
> Date: `03/19/25 16:09:18`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/45dbb29b7129f3facc4a310dc5e5abc2eeb6e595...97043459a1967b539da755c2256eae51fe2b93be)

## Bug Fixes
* app update copy hidden folders (fixes issue with script compile)
* corrupted messages display(read xbus strings segfaults)

# [APX Ground Control v11.2.4](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.4) (02/17/25)

> Branch: `main`\
> Date: `02/17/25 08:58:38`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/757f338089034edbe03bb65e86405eedc05b49e6...6db16c4e192a8f69b742d1c7e4c4f570c6f4f9f1)

## New Features
* PFD airbrk instrument
* HAPS vars

## Bug Fixes
* servo config plugin crash

## Performance Enhancements
* datalink fifo via QQueue

# [APX Ground Control v11.2.3](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.3) (01/16/25)

> Branch: `main`\
> Date: `01/16/25 21:30:20`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/210229fedcd6c1fd1b36fbf9d14bc57d89f07f51...fb21faad071edf3179ec34c86651b52e618751a0)

## Bug Fixes
* entitlements list
* numbers warn colors
* PFD hover indicator

# [APX Ground Control v11.2.2](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.2) (01/06/25)

> Branch: `main`\
> Date: `01/06/25 19:17:09`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/04172f4f21c79c27c1d67d14f2312401f81d7cf6...0bd0cc48814f3df531041137bb45362cfdf24c15)

## New Features
* new mission protocol format
* Waypoint options AMSL, xtrack, vtrack

## Bug Fixes
* restore latest node conf
* script compiler enforce via option

# [APX Ground Control v11.2.1](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.1) (12/19/24)

> Branch: `main`\
> Date: `12/19/24 12:25:27`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/9e27f473d97a10f9754d5292445d5d1b97f90208...a6087379eccbd203ada95a1ab1fb06c16303dde5)

## Bug Fixes
* memory leak for joystick plugin

# [APX Ground Control v11.2.0](https://github.com/uavos/apx-gcs/releases/tag/release-11.2.0) (12/18/24)

> Branch: `main`\
> Date: `12/18/24 14:40:45`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/4ff1445905132122d572e51ff75009807ac1be73...fe34f8bb01884b0f6c205c96f1e11adee9a3d582)

## New Features
* Antenna Tracking System (ATS) control plugin

## Bug Fixes
* segfault on remote conf change
* subdirectory
* parameters saved wav announcement
* QML active focus op (closes [`86`](https://github.com/uavos/apx-gcs/issues/86))
* event overflows for SDL
* init SDL for macOS
* readme file

## Performance Enhancements
* fact lookup by name optimizations
* fact tree model queued response
* maps storage in files

# [APX Ground Control v11.1.17](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.17) (05/30/24)

> Branch: `main`\
> Date: `05/30/24 17:03:27`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/145a2911defe7aa9dc23bb0fdfcf838eeda109d7...ab9f993f32a6139903d8342c29ccc2aef8448a99)

## Bug Fixes
* xplane plugin universal binary
* XPDR protocol fix
* Vehicle display in XPDR downlink mode
* app loading ports enabling behavior

# [APX Ground Control v11.1.16](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.16) (04/24/24)

> Branch: `main`\
> Date: `04/24/24 16:05:30`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/0fdf2020589d4955289786c402cd444bd06d37b3...9397ad4321ab5d5a28249db6dec17c7db8112b3c)

## Bug Fixes
* mission title buffer overflow crash (closes [`71`](https://github.com/uavos/apx-gcs/issues/71))
* nodes plugin title

## Performance Enhancements
* move xplane models and files to another [repo](uavos/apx-sim-xpl)

# [APX Ground Control v11.1.15](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.15) (03/10/24)

> Branch: `main`\
> Date: `03/10/24 13:27:50`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b69c2fa4d3991cbee52dd8db13f2ffe0013666ee...c3ea5472029ada288896893dd175557198b705de)

## Bug Fixes
* [`27`](https://github.com/uavos/apx-gcs/issues/27) multi gcs commands unpack error
* multi GCS bundle unpack locally

# [APX Ground Control v11.1.14](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.14) (02/23/24)

> Branch: `main`\
> Date: `02/23/24 08:58:47`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/f69f9f789c1fca25dee2edd7948f6bd251196080...9b75ea65ba46fc209aeddf6930c831aa78963a25)

## Bug Fixes
* Autoupdate crush bug
* [`11`](https://github.com/uavos/apx-gcs/issues/11) Access modifiers order fix
* [`44`](https://github.com/uavos/apx-gcs/issues/44) exchange creating symlink on .xpl plugin
* [`45`](https://github.com/uavos/apx-gcs/issues/45) add exception check
* [`45`](https://github.com/uavos/apx-gcs/issues/45) plugins blacklisted on segfault

## Comments

**fix:[`44`](https://github.com/uavos/apx-gcs/issues/44) exchange creating symlink on .xpl plugin**

with copying of it

**fix:[`45`](https://github.com/uavos/apx-gcs/issues/45) add exception check**

to give other plugins chance
to go out of blacklist

**fix:[`45`](https://github.com/uavos/apx-gcs/issues/45) plugins blacklisted on segfault**

replace try-catch with removing plugin
from blacklist while dependency is loading

# [APX Ground Control v11.1.13](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.13) (12/17/23)

> Branch: `main`\
> Date: `12/17/23 17:00:39`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b4c109c4940b041735ffc0ba3f814f40c538f8a8...31601115bbb32ed7028b73c8671fa2daa19f2af1)

## New Features
* send position fix command for `AHRS`
* system LLVM support for script compiler

## Bug Fixes
* default units precision

# [APX Ground Control v11.1.12](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.12) (11/05/23)

> Branch: `main`\
> Date: `11/05/23 19:00:38`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/fe39810c4d78805213a6e01c6baa931da7f8a5fc...890bfbe7d8a9a88c1597c7c1953090525b965b56)

## Bug Fixes
* datalink server TCP transport between apps

# [APX Ground Control v11.1.11](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.11) (09/15/23)

> Branch: `main`\
> Date: `09/15/23 11:09:32`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/e2f755a458616e70a96277cb47e1963c7cf6aaeb...b0cd14a0758ca5427e7af77262d02abad06856ee)

## New Features
* GNSS Jamming/Spoofing Simulation
* Estimated position error display on map view

## Bug Fixes
* CpuID for Linux
* sim plugin AP link timeouts and UDP reconnect

# [APX Ground Control v11.1.10](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.10) (07/10/23)

> Branch: `main`\
> Date: `07/10/23 20:33:16`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/5e4a5e450873a691878a6187e946fdaddfc2a941...5f68765c2b6a39a4bb8551e08ecc63562fe2f8f2)

## New Features
* TCP datalink uses COBS codec
* UDP datalink server
* UDP for simulator link

## Bug Fixes
* server discovery via UDP

# [APX Ground Control v11.1.9](https://github.com/uavos/apx-gcs/releases/tag/release-11.1.9) (06/21/23)

> Branch: `main`\
> Date: `06/21/23 12:24:54`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/96357916c51c4147ba3fd842eb5605d0a8413d56...5e4a5e450873a691878a6187e946fdaddfc2a941)

## New Features
* WASM console `dump` function
* WASM scripting helpers
* Mandala status display
* telemetry auto sync dataset option
* mandala silent send value method
* multiline node messages
* VCP to SerialPort forwarding plugin

## Bug Fixes
* apxfw versioning and updates
* RSS ground and onboard display
* vscode search paths
* WASM math lib warnings
* TTS config
* mandala report menu URL
* empty telemetry stream support
* telemetry initial values recording
* engine start switch on multi GCS bug
* node download with no files
* mandala send value units conversion
* COBS encoder
* firmware versions handling
* run docker image
* local build by dockerfile
* CI MacOS build
* export vehicle config from `REPLAY`
* mission export title
* SerialPort forwarding plugin
* Qt5.15.10 compatibility (remove itemsoverlay on map)

## Performance Enhancements
* remove group mandala facts from data streams
* telemetry datasets selection

# [APX Ground Control v11.0.221](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.221) (05/20/21)

> Branch: `main`\
> Date: `05/20/21 17:15:21`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/a14bcb5131f7d42477dbceedec712aca1f4b70c4...e9e9e456ac12af6ef61c60baa0d3212021858137)

## New Features
* home point update function
* run guard to detect multiple GCS instances
* multi GCS node parameters updates
* time units editors and delegates
* file sharing available to JS context
* vscode script editor option
* default sim config update
* qml script edit with title field

## Bug Fixes
* runway map item circle coordinate
* mission runway option pack
* nodes config save when updated from remote GCS
* Fact buttons tooltips by press and hold
* POI timeout in minutes
* terminal list views auto scrolling
* sites editor

# [APX Ground Control v11.0.199](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.199) (05/08/21)

> Branch: `main`\
> Date: `05/08/21 16:18:26`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/4254a3cf919d1d4df35bd748ab26be72359ee393...2f85b8fb890eec22324ef47bd7c813904ed22e95)

## New Features
* simulator slip angle simulation
* crosstrack error map display
* taxiway select buttons

## Bug Fixes
* runway shows original circle on landing

# [APX Ground Control v11.0.190](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.190) (05/05/21)

> Branch: `main`\
> Date: `05/05/21 10:47:11`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/810d295fafd4f5180bf7acea4f162f2bdf78ea47...ef884ee32af3cc1d02046064cd72b67dec4f226c)

## New Features
* flyTo JS helper and coordinate type conversion
* docs update

## Bug Fixes
* flyHere command fix
* xplane crash on exit with APX plugin loaded (closes [`13`](https://github.com/uavos/apx-gcs/issues/13))
* docs link in HTTP service
* GCS crashes when connecting joystick
* telemetry byte values unpack handling
* vehicle label size grow bug
* multi-platform font sizes

## Performance Enhancements
* UI fonts and scale factors refactoring
* JS calculations optimizations

# [APX Ground Control v11.0.186](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.186) (05/04/21)

> Branch: `main`\
> Date: `05/04/21 17:41:59`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/810d295fafd4f5180bf7acea4f162f2bdf78ea47...abc3f9e8ff6d3fe1a27bb3ac8909f2605e9b131d)

## New Features
* flyTo JS helper and coordinate type conversion
* docs update

## Bug Fixes
* flyHere command fix
* xplane crash on exit with APX plugin loaded (closes [`13`](https://github.com/uavos/apx-gcs/issues/13))
* docs link in HTTP service
* GCS crashes when connecting joystick
* telemetry byte values unpack handling

## Performance Enhancements
* UI fonts and scale factors refactoring
* JS calculations optimizations

# [APX Ground Control v11.0.156](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.156) (04/20/21)

> Branch: `main`\
> Date: `04/20/21 17:42:53`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b8006770cebb6185cf73e9c895ef55a5cadbc2cb...1dea988aed478483b83b23c9fdd60279d669d0ed)

## New Features
* WASM examples
* Datalink ESC uart codec
* AHRS validity flags on EFIS
* GYRO and ACC validity flags on EFIS
* airbrakes buttons on landing instrument

## Bug Fixes
* fresh install errors fix

## Performance Enhancements
* central settings file source path
* move all js functions to `gsc.js` file
* database for node parameters meta data

# [APX Ground Control v11.0.154](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.154) (04/20/21)

> Branch: `main`\
> Date: `04/20/21 17:00:50`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b8006770cebb6185cf73e9c895ef55a5cadbc2cb...3d9a84a53047e9c81dec890fceb4f8e4b14e0c61)

## New Features
* WASM examples
* Datalink ESC uart codec
* AHRS validity flags on EFIS
* GYRO and ACC validity flags on EFIS
* airbrakes buttons on landing instrument

## Bug Fixes
* fresh install errors fix

## Performance Enhancements
* central settings file source path
* move all js functions to `gsc.js` file
* database for node parameters meta data

# [APX Ground Control v11.0.141](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.141) (04/17/21)

> Branch: `main`\
> Date: `04/17/21 16:15:32`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/6400f69dddc848ba57d054b139a188b1259f6c76...29870d2ec82ee4301f7ca367f397182292c17c82)

## New Features
* Node modules tool reset function
* EFIS cursor on controlled areas
* node `alive` property
* Vehicle identity conflicts resolution

## Performance Enhancements
* disable telemetry on upgrading
* node modules addressing through indexes

# [APX Ground Control v11.0.134](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.134) (04/15/21)

> Branch: `main`\
> Date: `04/15/21 16:02:57`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/645a51fc17097c91c21a8d2795657e946a4165f6...d4898dc000ad37a40b180c0b031c4549151ca31e)

## New Features
* OTA firmware upgrade
* vehicles deletion function

## Bug Fixes
* variant data formats parsers

## Performance Enhancements
* plugins load crash protection blacklist

# [APX Ground Control v11.0.128](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.128) (04/13/21)

> Branch: `main`\
> Date: `04/13/21 21:32:54`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/c3f6d7a0f344b37c066d7e8f94c174ea7484ec40...11ea326501522f894ff58a4f5a03b5537a1997de)

## New Features
* long text display elide options
* Datalink Inspector plugin
* telemetry files share
* node modules tool
* default templates import: telemetry and configs
* AP configuration import substitutions
* takeoff condition detector for auto recording

## Bug Fixes
* apxfw package parsing
* error string description
* reserved fact names (closes [`9`](https://github.com/uavos/apx-gcs/issues/9))
* telemetry recorder reset by time shift
* telemetry chart remember shown curves
* js scripting commands and shortcuts
* shortcuts plugin failure

## Performance Enhancements
* http service as plugin
* mandala units conversion for radians

# [APX Ground Control v11.0.126](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.126) (04/13/21)

> Branch: `main`\
> Date: `04/13/21 17:34:19`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/c3f6d7a0f344b37c066d7e8f94c174ea7484ec40...9a69088d88eca14e0d0cc47cebdb6e8df1c8969d)

## New Features
* long text display elide options
* Datalink Inspector plugin
* telemetry files share
* node modules tool
* default templates import: telemetry and configs
* AP configuration import substitutions
* takeoff condition detector for auto recording

## Bug Fixes
* apxfw package parsing
* error string description
* reserved fact names (closes [`9`](https://github.com/uavos/apx-gcs/issues/9))
* telemetry recorder reset by time shift
* telemetry chart remember shown curves
* js scripting commands and shortcuts

## Performance Enhancements
* http service as plugin
* mandala units conversion for radians

# [APX Ground Control v11.0.49](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.49) (03/13/21)

> Branch: `main`\
> Date: `03/13/21 12:18:18`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/356dc7f314153a8402e70f4fe349a072172a1440...cf7cce604973d45e8f9c4e77e02ec934b3f54779)

## New Features
* TECS weighting factor instrument

## Bug Fixes
* linux fullscreen (closes [`1`](https://github.com/uavos/apx-gcs/issues/1))
* fact button anchors and text elide (closes [`4`](https://github.com/uavos/apx-gcs/issues/4))
* fact name restrictions (closes [`5`](https://github.com/uavos/apx-gcs/issues/5))
* terminal autocomplete (closes [`10`](https://github.com/uavos/apx-gcs/issues/10))
* js objects write protection (closes [`12`](https://github.com/uavos/apx-gcs/issues/12))
* apxfw package parsing for firmware updates

# [APX Ground Control v11.0.47](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.47) (03/12/21)

> Branch: `main`\
> Date: `03/12/21 21:38:40`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/356dc7f314153a8402e70f4fe349a072172a1440...4bb8f87b1be031b1ccadbac6f37fb41248016866)

## New Features
* TECS weighting factor instrument

## Bug Fixes
* linux fullscreen (closes [`1`](https://github.com/uavos/apx-gcs/issues/1))
* fact button anchors and text elide (closes [`4`](https://github.com/uavos/apx-gcs/issues/4))
* fact name restrictions (closes [`5`](https://github.com/uavos/apx-gcs/issues/5))
* terminal autocomplete (closes [`10`](https://github.com/uavos/apx-gcs/issues/10))
* js objects write protection (closes [`12`](https://github.com/uavos/apx-gcs/issues/12))
* apxfw package parsing for firmware updates

# [APX Ground Control v11.0.39](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.39) (03/10/21)

> Branch: `main`\
> Date: `03/10/21 21:48:44`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/626cd9a9a72290a6bcf916e002749acc9f3ad20a...db5daba6f55d64ac76e15954e3160df85fb47ada)

## New Features
* mission share formats

## Bug Fixes
* release notes
* linux auto updates
* build cmake issues (closes [`3`](https://github.com/uavos/apx-gcs/issues/3))
* mission storage and export

# [APX Ground Control v11.0.37](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.37) (03/10/21)

> Branch: `main`\
> Date: `03/10/21 20:36:03`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/626cd9a9a72290a6bcf916e002749acc9f3ad20a...6cbf0803b783e6db0cdd1897194de8583323ac42)

## New Features
* mission share formats

## Bug Fixes
* release notes
* linux auto updates
* build cmake issues (closes [`3`](https://github.com/uavos/apx-gcs/issues/3))
* mission storage and export

# [APX Ground Control v11.0.35](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.35) (03/10/21)

> Branch: `main`\
> Date: `03/10/21 15:00:42`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/626cd9a9a72290a6bcf916e002749acc9f3ad20a...30e7e7b2c7577d6ae18c9a47d2603a3e656851f1)

## New Features
* mission share formats

## Bug Fixes
* release notes
* linux auto updates
* build cmake issues (closes [`3`](https://github.com/uavos/apx-gcs/issues/3))
* mission storage and export

# [APX Ground Control v11.0.32](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.32) (03/09/21)

> Branch: `main`\
> Date: `03/09/21 21:58:59`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/626cd9a9a72290a6bcf916e002749acc9f3ad20a...2644b1653be41a79a3e130ac77a255f9bb409da7)

## New Features
* mission share formats

## Bug Fixes
* release notes
* linux auto updates
* build cmake issues (closes [`3`](https://github.com/uavos/apx-gcs/issues/3))
* mission storage and export

# [APX Ground Control v11.0.22](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.22) (02/21/21)

> Branch: `dev`\
> Date: `02/21/21 15:16:41`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/79a97d9018c7e2812766ea1d88fe5b1b260c8027...52295e73f4dd9c6c8b559fe2b94daf263051f77b)

## Bug Fixes
* about dialog info
* xpl plugin crash
* linux SIL locations

## Performance Enhancements
* value text property with no units

# [APX Ground Control v11.0.17](https://github.com/uavos/apx-gcs/releases/tag/release-11.0.17) (02/19/21)

> Branch: `main`\
> Date: `02/19/21 23:18:02`\
> Diff: [uavos/apx-gcs](https://github.com/uavos/apx-gcs/compare/b42c313a266a90c253209b9cf3423ca89f81840c...7a07f00720c443bfd00a00712afd26761fca1b6d)

## New Features
* CI releases
* build instructions
* link to firmware repository

## Bug Fixes
* VideoStreaming GL context on minimal platform
* macos build name
* xplane simulation from APXFW
* pre-release
* SITL simulation
* sparkle nodmg delta files

