// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package desktopcontroller

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"github.com/fvwmorg/FvwmPrompt/internal/desktopsettings"
)

func desktopConfiguration(message string) (string, string, bool) {
	const prefix = "*FvwmDesktop"
	if len(message) < len(prefix) || !strings.EqualFold(message[:len(prefix)], prefix) {
		return "", "", false
	}
	text := strings.TrimPrefix(message[len(prefix):], ":")
	key, value, _ := strings.Cut(strings.TrimSpace(text), " ")
	return strings.ToLower(key), strings.TrimSpace(value), true
}
func identifier(text string) bool {
	if len(text) < 1 || len(text) > 64 {
		return false
	}
	for _, c := range text {
		if !(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' || c == '-') {
			return false
		}
	}
	return true
}
func wordCount(argument string, count int) ([]string, error) {
	words := splitFields(argument)
	if len(words) != count {
		return nil, errors.New("Invalid desktop arguments")
	}
	return words, nil
}
func (d *Controller) Handle(message string) {
	command, argument, _ := strings.Cut(strings.TrimSpace(message), " ")
	if err := d.handle(command, argument); err != nil {
		d.notice(err.Error())
	}
}
func (d *Controller) handle(command, argument string) error {
	switch command {
	case "dock":
		return d.startDocking(argument)
	case "dock-control":
		return d.dockingAction(argument)
	case "overview":
		if argument != "" {
			return errors.New("overview takes no arguments")
		}
		return d.startPaletteMode(true)
	case "scratchpad", "scratchpad-retry":
		words, err := wordCount(argument, 1)
		if err != nil {
			return err
		}
		verb := "toggle"
		if command == "scratchpad-retry" {
			verb = "retry"
		}
		return d.scratchpadAction(words[0], verb)
	case "scratchpads":
		if argument != "" {
			return errors.New("scratchpads takes no arguments")
		}
		return d.startScratchpads()
	case "scratchpad-control":
		return d.scratchpadControl(argument)
	case "palette":
		if argument != "" {
			return errors.New("palette takes no arguments")
		}
		return d.startPalette()
	case "palette-control":
		return d.paletteControl(argument)
	case "palette-state":
		return d.paletteState(argument)
	case "preview-choose-editor":
		e, changes, err := d.editorValues(argument)
		if err != nil {
			return err
		}
		arguments := e.token
		for _, key := range e.keys {
			arguments += " " + fmt.Sprint(changes[key])
		}
		rows := []desktopsettings.Row{}
		for _, key := range e.keys {
			if desktopsettings.PreviewKey(key) {
				rows = append(rows, desktopsettings.Row{title(key) + ": " + fmt.Sprint(changes[key]),
					"SendToModule FvwmDesktop preview-resource-editor " + key + " " + arguments})
			}
		}
		if len(rows) == 0 {
			return errors.New("This editor supports save/apply only")
		}
		d.menu(desktopsettings.Menu{Name: "SlateSettingsPreviewChoice", Title: "Preview one setting", Rows: rows})
		// Keep the current menu palette/font without showing the editor text
		// through this chooser. Other menus retain their requested opacity.
		d.emit("CopyMenuStyle * SlateSettingsPreviewChoiceStyle")
		d.emit("MenuStyle SlateSettingsPreviewChoiceStyle !Translucent")
		d.emit("ChangeMenuStyle SlateSettingsPreviewChoiceStyle SlateSettingsPreviewChoice")
		d.emit("Popup SlateSettingsPreviewChoice")
		return d.fatal
	case "preview-resource-editor":
		key, arguments, found := strings.Cut(argument, " ")
		if !found || !desktopsettings.PreviewKey(key) {
			return errors.New("Invalid preview setting")
		}
		e, changes, err := d.editorValues(arguments)
		if err != nil {
			return err
		}
		value, ok := changes[key]
		if !ok {
			return errors.New("This editor has no " + key + " draft")
		}
		if err := d.preview.startResource(key, value, &draft{e.scope, e.generation, changes}); err != nil {
			return err
		}
		d.retireEditor()
	case "preview-resource":
		words, err := wordCount(argument, 3)
		if err != nil {
			return err
		}
		if words[0] != d.instance {
			return nil
		}
		value, err := desktopsettings.Value(words[1], words[2], true)
		if err != nil {
			return err
		}
		return d.preview.startResource(words[1], value, nil)
	case "preview-editor":
		e, changes, err := d.editorValues(argument)
		if err != nil {
			return err
		}
		raw, ok := changes["launcher_opacity"]
		if !ok {
			return errors.New("This editor has no launcher opacity draft")
		}
		_, effective, err := d.prepare(changes)
		if err != nil {
			return err
		}
		if err := previewPresentation(effective); err != nil {
			return err
		}
		if err := d.preview.start(raw.(int), true, &draft{e.scope, e.generation, changes}); err != nil {
			return err
		}
		d.retireEditor()
	case "preview-palette-editor", "preview-appearance-editor":
		e, changes, err := d.editorValues(argument)
		if err != nil {
			return err
		}
		key := strings.TrimSuffix(strings.TrimPrefix(command, "preview-"), "-editor")
		value, ok := changes[key].(string)
		if !ok {
			return errors.New("This editor has no " + key + " draft")
		}
		if err := d.preview.startResource(key, value, &draft{e.scope, e.generation, changes}); err != nil {
			return err
		}
		d.retireEditor()
	case "preview-palette", "preview-appearance":
		words, err := wordCount(argument, 2)
		if err != nil {
			return err
		}
		if words[0] != d.instance {
			return nil
		}
		return d.preview.startResource(strings.TrimPrefix(command, "preview-"), words[1], nil)
	case "preview-contrast-editor":
		e, changes, err := d.editorValues(argument)
		if err != nil {
			return err
		}
		if _, ok := changes["contrast"]; !ok {
			return errors.New("This editor has no contrast draft")
		}
		if err := d.preview.startResource("contrast", changes["contrast"], &draft{e.scope, e.generation, changes}); err != nil {
			return err
		}
		d.retireEditor()
	case "preview-contrast":
		words, err := wordCount(argument, 1)
		if err != nil {
			return err
		}
		if words[0] != d.instance {
			return nil
		}
		return d.preview.startContrast(nil)
	case "preview-opacity", "preview-setting":
		words, err := wordCount(argument, 2)
		if err != nil {
			return err
		}
		if words[0] != d.instance {
			return nil
		}
		opacity, err := desktopsettings.Value("launcher_opacity", words[1], true)
		if err != nil {
			return err
		}
		return d.preview.start(opacity.(int), command == "preview-setting", nil)
	case "preview-control":
		words, err := wordCount(argument, 3)
		if err != nil {
			return err
		}
		if words[0] == d.instance {
			return d.preview.action(words[1], words[2])
		}
	case "ipc-request":
		d.ipc(argument)
	case "binding-menu-popdown":
		return d.bindingMenuPopdown(argument)
	case "bindings":
		return d.bindingStats(argument)
	case "barrier":
		if identifier(argument) {
			d.emit("Echo " + argument)
		}
	case "set":
		key, value, _ := strings.Cut(argument, " ")
		parsed, err := desktopsettings.Value(key, value, true)
		if err != nil {
			return err
		}
		return d.changeSettings(values{key: parsed})
	case "toggle":
		raw, ok := d.saved[argument].(bool)
		if !ok {
			return errors.New("Unknown setting")
		}
		return d.changeSettings(values{argument: !raw})
	case "reset":
		return d.resetSettings(argument)
	case "retry-native-settings":
		if argument != "" {
			return errors.New("retry-native-settings takes no arguments")
		}
		return d.retryNativeSettings()
	case "reload-theme":
		if argument != "" {
			return errors.New("reload-theme takes no arguments")
		}
		return d.reloadTheme()
	case "reload-settings":
		if argument != "" {
			return errors.New("reload-settings takes no arguments")
		}
		return d.reloadSettings()
	case "clipboard-history":
		if argument != "" {
			return errors.New("clipboard-history takes no arguments")
		}
		return d.openClipboardHistory()
	case "clipboard-control":
		return d.clipboardControl(argument)
	case "settings":
		if argument == "" {
			argument = "all"
		}
		if err := d.settingsMenu(argument); err != nil {
			return err
		}
		d.emit("Menu SlateSettings Monitor c c")
	case "edit-settings":
		if argument == "" {
			argument = "all"
		}
		return d.editSettings(argument, false, nil)
	case "apply-settings":
		_, changes, err := d.editorValues(argument)
		if err != nil {
			return err
		}
		return d.changeSettings(changes)
	case "cancel-settings", "defaults-settings":
		e, err := d.currentEditor(argument)
		if err != nil {
			return err
		}
		if command == "cancel-settings" {
			d.retireEditor()
		} else {
			return d.editSettings(e.scope, true, nil)
		}
	case "query-settings":
		token, scope, _ := strings.Cut(argument, " ")
		if !identifier(token) {
			return errors.New("Invalid settings query token")
		}
		if scope == "" {
			scope = "all"
		}
		result, err := d.query(scope, nil, nil)
		if err != nil {
			return err
		}
		keys, _ := desktopsettings.Scope(scope)
		for _, key := range keys {
			data, _ := json.Marshal(result[key])
			d.emit("Echo desktop-settings-" + token + " " + key + " " + string(data))
		}
		d.emit("Echo desktop-settings-" + token + " done")
	case "times":
		words, err := wordCount(argument, 2)
		if err != nil {
			return err
		}
		return d.changeSettings(values{"day": words[0], "night": words[1]})
	case "schedule":
		d.form("SlateScheduleForm", desktopsettings.Schedule(d.effective), false)
	case "inspect":
		return d.startInspection(argument)
	case "inspect-control":
		return d.inspectionControl(argument)
	case "launch-activity":
		if argument != "" {
			return errors.New("launch-activity takes no arguments")
		}
		return d.startStartupActivity()
	case "startup-control":
		return d.startupControl(argument)
	case "check-config":
		if argument != "" {
			return errors.New("check-config takes no module arguments; it checks local.config")
		}
		return d.startCheck()
	case "check-page":
		words, err := wordCount(argument, 2)
		if err != nil {
			return err
		}
		page, err := strconv.Atoi(words[1])
		if err != nil {
			return err
		}
		return d.showReport(words[0], page)
	case "refresh":
		if width, err := strconv.Atoi(argument); err == nil && width >= 0 {
			d.width = width
		}
		d.clock = ""
		// The bar may have been recreated; its next status projection must
		// be submitted even when the sampled text has not changed.
		d.statusLabel = ""
		return d.theme(true)
	case "discover":
		d.requestMenuJob("apps")
	case "search":
		runes := []rune(argument)
		query := string(runes[:min(80, len(runes))])
		d.applicationMenu(&query)
	case "launch-bound":
		words, err := wordCount(argument, 3)
		if err != nil {
			return err
		}
		if words[0] != d.instance || words[1] != d.appGeneration ||
			d.appGeneration == "" {
			return errors.New("Application menu is stale; close it and refresh applications")
		}
		return d.launchApplication(words[2])
	case "launch":
		return d.launchApplication(argument)
	case "terminal":
		d.term(nil, "")
	case "run":
		if argument != "" {
			d.spawn([]string{"/bin/sh", "-c", argument}, "")
		}
	case "calendar":
		now := time.Now()
		first := time.Date(now.Year(), now.Month(), 1, 12, 0, 0, 0, now.Location())
		days := first.AddDate(0, 1, -1).Day()
		lines := []string{fmt.Sprintf("%s %d", now.Month(), now.Year()), "Mo Tu We Th Fr Sa Su"}
		line := ""
		offset := (int(first.Weekday()) + 6) % 7
		for i := 0; i < offset; i++ {
			line += "   "
		}
		for day := 1; day <= days; day++ {
			line += fmt.Sprintf("%2d ", day)
			if (day+offset)%7 == 0 || day == days {
				lines = append(lines, strings.TrimRight(line, " "))
				line = ""
			}
		}
		rows := []desktopsettings.Row{}
		for _, line := range lines {
			rows = append(rows, desktopsettings.Row{line, "Nop"})
		}
		d.menu(desktopsettings.Menu{Name: "SlateCalendar", Title: "Calendar", Rows: rows})
		d.emit("Menu SlateCalendar Monitor c c")
	case "files":
		home, _ := os.UserHomeDir()
		d.openDirectory(home)
	case "files-up":
		d.openDirectory(filepath.Dir(d.directory))
	case "files-browser":
		return d.openFilesBrowser(argument)
	case "files-terminal":
		d.term(nil, d.directory)
	case "file":
		index, err := strconv.Atoi(argument)
		if err != nil || index < 0 || index >= len(d.files) {
			return errors.New("File selection is out of range")
		}
		file := d.files[index]
		info, err := os.Stat(file.path)
		if err == nil && info.IsDir() {
			d.openDirectory(file.path)
		} else if found("xdg-open") != "" {
			d.spawn([]string{"xdg-open", file.path}, "")
		} else {
			d.term([]string{"less", "--", file.path}, "")
		}
	case "displays":
		if found("xrandr") != "" {
			d.term([]string{"xrandr", "--query"}, "")
		} else {
			d.notice("xrandr is unavailable on this system.")
		}
	case "network":
		if path := found("ifconfig"); path != "" {
			d.term([]string{path, "-a"}, "")
		} else if path := found("ip"); path != "" {
			d.term([]string{path, "address"}, "")
		} else {
			d.notice("No network information command is available.")
		}
	case "monitor":
		d.term([]string{"top"}, "")
	case "screenshot":
		d.screenshot()
	case "lock":
		d.lock()
	case "volume":
		if d.systemBinding.lost || d.closed {
			return errors.New("Sound control is unavailable; wait for a fresh desktop status result")
		}
		if argument == "up" || argument == "down" || argument == "mute" {
			d.workerJob("volume", "volume", values{"system": d.system, "action": argument})
		}
	case "notification-policy":
		if argument != "" {
			return errors.New("notification-policy takes no arguments")
		}
		if !d.ready || d.closed {
			return errors.New("Desktop is not ready")
		}
		d.projectNotificationPolicy()
	case "session-panel":
		if argument != "" {
			return errors.New("session-panel takes no arguments")
		}
		return d.startSessionPanel()
	case "session-power-probe":
		if argument != "" {
			return errors.New("session-power-probe takes no arguments")
		}
		return d.startSessionRequest("power-probe", nil)
	case "session-control":
		return d.sessionPanelControl(argument)
	case "confirm":
		return d.confirmSessionAction(argument)
	case "session-confirm":
		return d.sessionConfirmationControl(argument)
	case "session":
		if argument == "logout" {
			return d.startLogout(nil)
		} else if argument == "poweroff" || argument == "reboot" {
			d.power(argument)
		}
	}
	return d.fatal
}
func (d *Controller) tick() {
	d.nativeTick(time.Now())
	d.sessionTick()
	d.pollBrowserLaunches()
	d.pollLocker()
	d.preview.tick()
	d.publishThemeReload()
	d.paletteTick()
	d.scratchpadTick()
	d.dockingTick(time.Now())
	if d.editor != nil && !time.Now().Before(d.editor.deadline) {
		d.retireEditor()
	}
	clock := time.Now().Format("Mon 02 Jan  15:04")
	if clock != d.clock {
		d.button("clock", clock)
		d.clock = clock
		if err := d.theme(false); err != nil {
			d.notice(err.Error())
		}
	}
	d.pollJobs()
}

func (d *Controller) launchApplication(argument string) error {
	if err := d.requireApplications(); err != nil {
		return err
	}
	index, err := strconv.Atoi(argument)
	if err != nil || index < 0 || index >= len(d.apps) {
		return errors.New("Application selection is out of range")
	}
	app := d.apps[index]
	cwd := ""
	if app.Cwd != nil {
		cwd = *app.Cwd
	}
	argv := app.Argv
	if app.Terminal {
		if len(d.terminal) == 0 {
			d.notice("No terminal found. Set FVWM_TERMINAL to your terminal command.")
			return d.fatal
		}
		argv = append(append(append([]string{}, d.terminal...), "-e"), argv...)
	}
	d.spawnStartup(argv, cwd, app.Startup)
	return d.fatal
}
