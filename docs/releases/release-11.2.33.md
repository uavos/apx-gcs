# New Features
* show read only badge in the map
* restore VCP forwarding enable
* edit joystick user configs without connected device
* move Set home and Fix position to nested INS menu
* CloseOnTrigger closes the whole menu, add BackOnTrigger
* show joystick disconnect reason
* application icon for registered file types on Linux
* xplane catapult launcher
* serial console raw record, view updates in portions

# Bug Fixes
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

# Performance Enhancements
* use shared net module

# Documentation Changes
* joystick configs of SDL HIDAPI controllers are not migrated

# Comments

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
