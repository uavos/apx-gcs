/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
import QtQuick
import QtCore
import QtQml.Models
import Qt.labs.folderlistmodel

import Apx.Application

/*
    Checklist plugin: aircraft check procedure driven by a Markdown file.

    Procedures live in <Documents>/UAVOS/Checklists/*.md. The first file (by name) whose name is
    the beginning of the current unit callsign (case insensitive: Borey-123 -> borey.md) is the
    procedure of that unit; no file, no checklist.

    A plugin may carry procedures in its resources: it adds their folder to `ui.checklists`
    while it is loaded. These folders are looked up first, the user's folder after them, so
    the procedure of a plugin goes before the user's one for the same callsign, and the units
    the plugin has no procedure for keep the user's files.

    Loaded in stages: this file only looks the file up (stage 1); while one exists
    ChecklistLauncher, the task bar button, is loaded (stage 2); the button loads Checklist,
    the engine with its window, on press (stage 3). Nothing else exists until it is needed.

    The check is started on the ground only: the button is shown and Start works while the
    unit is in TAXI, not in the air and the uplink is enabled (`blocked` names the reason
    otherwise). A running check is never interrupted by the engine: modes and takeoff are
    the procedure's own business, and a procedure that must keep the aircraft on the ground
    blocks the takeoff itself (see README). With `checklistAuto` set by the main layout
    (the lite profile) the checklist opens itself when the unit enters TAXI.
*/

AppPlugin {
    id: plugin

    title: qsTr("Checklist")
    descr: qsTr("Aircraft check procedures")
    icon: "clipboard-check"

    // ---------------------------------------------------------------- launch conditions
    readonly property var f_mode: mandala.cmd.proc.mode
    readonly property var f_inair: mandala.cmd.ins.inair
    readonly property var f_sysmode: mandala.est.sys.mode
    readonly property bool airborne: f_inair.value == ins_inair_yes || f_sysmode.text === "airborne"
    // why the check cannot be started now, empty when it can
    readonly property string blocked: airborne ? qsTr("The aircraft is in the air")
                                    : f_mode.value != proc_mode_TAXI ? qsTr("Switch the aircraft to TAXI")
                                    : apx.datalink.readonly.value ? qsTr("Uplink is disabled")
                                    : ""

    // main layout flag (lite profile): open the checklist when the check becomes possible
    uiComponent: "main"
    property bool autoOpen: false
    onConfigure: {
        autoOpen = ui.main.checklistAuto === true
        // every plugin is loaded by now
        pluginDirs = ui.checklists ? ui.checklists : []
    }

    // ---------------------------------------------------------------- procedure file
    readonly property string dir: StandardPaths.writableLocation(StandardPaths.DocumentsLocation) + "/UAVOS/Checklists"
    readonly property string callsign: apx.fleet.current ? apx.fleet.current.title : ""
    property string file: ""         // procedure of the current unit, empty when there is none

    FolderListModel {
        id: folder
        folder: plugin.dir
        nameFilters: ["*.md"]
        caseSensitive: false
        sortField: FolderListModel.Name
        sortCaseSensitive: false
        showDirs: false
        onCountChanged: plugin.match()
        onStatusChanged: if(status === FolderListModel.Ready) plugin.match()
    }
    // Folders of the procedures brought by plugins, e.g. "qrc:/<Name>/checklists":
    //     ui.checklists = (ui.checklists || []).concat("qrc:/<Name>/checklists")
    property var pluginDirs: []
    Instantiator {
        id: pluginFolders
        model: plugin.pluginDirs
        delegate: FolderListModel {
            folder: modelData
            nameFilters: ["*.md"]
            caseSensitive: false
            sortField: FolderListModel.Name
            sortCaseSensitive: false
            showDirs: false
            onCountChanged: plugin.match()
            onStatusChanged: if(status === FolderListModel.Ready) plugin.match()
        }
        onObjectAdded: plugin.match()
        onObjectRemoved: plugin.match()
    }

    onCallsignChanged: match()
    // the first file (by name) of the folder that starts the callsign
    function matchIn(files, cs)
    {
        for (var i = 0; i < files.count; ++i) {
            var n = String(files.get(i, "fileBaseName")).toLowerCase()
            if(n && cs.indexOf(n) === 0) return String(files.get(i, "filePath"))
        }
        return ""
    }
    // the folders of plugins go first, in the order they are listed, then the user's folder
    function match()
    {
        var cs = callsign.toLowerCase()
        var found = ""
        if(cs){
            for (var i = 0; i < pluginFolders.count && !found; ++i) {
                var files = pluginFolders.objectAt(i)
                if(files) found = matchIn(files, cs)
            }
            if(!found) found = matchIn(folder, cs)
        }
        file = found
    }

    // stage 2: the task bar button exists while there is a procedure file
    Loader {
        active: plugin.file !== ""
        sourceComponent: ChecklistLauncher {
            file: plugin.file
            callsign: plugin.callsign
            blocked: plugin.blocked
            autoOpen: plugin.autoOpen
        }
    }
}
