# New Features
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

# Bug Fixes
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

# Refactoring
* extract ApxApp library
* move external plugins system to ApxApp
* drop unused releases list request

# Comments

**fix: keep the keychain untouched for plugins without an account**

The release info of a plugin repository marks that it has an account
("account": true). The keychain is read, written and cleared only for
a marked repository, so a public package never asks the keychain.

The user name entered before the token is kept in its field until the
token is entered.
