// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package desktopsettings

import (
	"encoding/hex"
	"errors"
	"fmt"
	"slices"
	"strings"
	"unicode"
)

const highContrastHint = "High contrast uses opaque surfaces; requested transparency and opacity are retained."

const wallpaperRetentionHint = "Wallpaper is retained; turn off Keep current wallpaper to apply."

func label(value string, limit int) string {
	var out []rune
	for _, c := range value {
		if unicode.IsPrint(c) && !strings.ContainsRune("\\\"$%&", c) {
			out = append(out, c)
		}
	}
	out = []rune(strings.TrimSpace(string(out)))
	if len(out) > limit {
		out = out[:limit]
	}
	return string(out)
}

func quote(value string) string { return `"` + label(value, 1024) + `"` }

func text(value any) string { return strings.ToLower(fmt.Sprint(value)) }

func title(value string) string {
	if value == "" {
		return value
	}
	return strings.ToUpper(value[:1]) + value[1:]
}

type Row [2]string

// MenuMessage identifies a fixed catalog key. Application and provider text
// stays in ordinary rows and never acquires localization by matching a key.
type MenuMessage string

type Menu struct {
	Name           string `json:"name"`
	Title          string `json:"title"`
	Rows           []Row  `json:"rows"`
	LocalizedTitle bool   `json:"localized_title,omitempty"`
	LocalizedRows  []int  `json:"localized_rows,omitempty"`
}

func NewLocalizedMenu(name string, title MenuMessage) Menu {
	return Menu{Name: name, Title: string(title), LocalizedTitle: true}
}

// AddMessage records the current index as rows are appended. Including this
// metadata in the retained projection binds locale routing to its revision.
func (menu *Menu) AddMessage(message MenuMessage, action string) {
	menu.LocalizedRows = append(menu.LocalizedRows, len(menu.Rows))
	menu.Rows = append(menu.Rows, Row{string(message), action})
}

func (menu Menu) IsLocalizedRow(index int) bool {
	return slices.Contains(menu.LocalizedRows, index)
}

type EditorPlan struct {
	Keys  []string `json:"keys"`
	Lines []string `json:"lines"`
}

func Editor(s Snapshot,
	scope string,
	defaults bool,
	draft Values,
	token string) (EditorPlan,
	error) {
	var plan EditorPlan
	if _, err := identity(token); err != nil {
		return plan, err
	}
	// group:desktop remains the complete data scope; native editing opens its
	// compact default page, with explicit navigation to the two other axes.
	if scope == "group:desktop" {
		scope = "component:defaults"
	}
	keys, err := Scope(scope)
	if err != nil {
		return plan, err
	}
	// The all-settings command retains its existing appearance editor. Session
	// and tray controls use compact scopes, so larger fonts stay usable.
	if scope == "all" {
		appearance := keys[:0]
		for _, key := range keys {
			if !SessionKey(key) && !TrayKey(key) && !ApplicationKey(key) && !DesktopKey(key) {
				appearance = append(appearance, key)
			}
		}
		keys = appearance
	}
	presentation, err := ResolvePresentation(s.Effective)
	if err != nil {
		return plan, err
	}
	groups := []string{}
	for _, key := range keys {
		item, _ := find(key)
		if !has(groups, item.Group) {
			groups = append(groups, item.Group)
		}
	}
	for _, group := range groups {
		for _, key := range keys {
			item, _ := find(key)
			if item.Group == group {
				plan.Keys = append(plan.Keys, key)
			}
		}
	}
	if draft != nil {
		if len(draft) != len(keys) {
			return plan, errors.New("Incomplete settings editor draft")
		}
		for _, key := range keys {
			if _, err := Value(key, draft[key], false); err != nil {
				return plan, err
			}
		}
	}
	lines := []string{`Title "Desktop settings"`,
		"Colorset 2",
		"ItemColorset 12",
		"Line left",
		`Text "Edit saved preferences. Apply saves them together."`}
	if presentation.Contrast == "high" || has(keys, "contrast") {
		lines = append(lines, "Line left", "Text "+quote(highContrastHint))
	}
	if len(keys) > 0 && SessionKey(keys[0]) {
		lines[0] = `Title "Session settings"`
		lines = append(lines, "Line left", `Text "Bus policy applies at next login."`,
			"Line left", `Text "Power, notifications and DND need a live handshake."`)
	}
	if len(keys) > 0 && TrayKey(keys[0]) {
		lines[0] = `Title "Tray settings"`
		lines = append(lines, "Line left",
			`Text "Enablement requests the optional tray; another owner may refuse it."`)
	}
	if len(keys) > 0 && ApplicationKey(keys[0]) {
		lines[0] = `Title "Application preferences"`
		lines = append(lines, "Line left", `Text "Supported clients choose which preferences they use."`,
			"Line left", `Text "Empty font/theme fields and size zero inherit existing preferences."`,
			"Line left", "Label native_state 42 "+quote("Native: "+s.Native.Readiness),
			"Line left", "Label native_resource 42 "+quote("Cursor resources: "+s.Native.ResourceState),
			"Line left", "Label native_reason 42 "+quote("Reason: "+s.Native.Reason),
			`Button continue "Retry native publication" F4`,
			"Command SendToModule FvwmDesktop retry-native-settings")
	}
	if len(keys) > 0 && DesktopKey(keys[0]) {
		lines[0] = `Title "Desktop component defaults"`
		switch scope {
		case "component:launcher":
			lines[0] = `Title "Launcher settings"`
		case "component:forms":
			lines[0] = `Title "Form settings"`
		}
		lines = append(lines, "Line left", `Text "Empty / Inherit: desktop default, then profile."`,
			"Line left", `Text "Launcher: after recovery. Forms: next start only."`)
		if has(keys, "desktop_icon_theme") {
			lines = append(lines, "Line left", `Text "Empty tray icon theme uses hicolor."`)
		}
	}

	previous := ""
	for _, key := range plan.Keys {
		item, _ := find(key)
		value := s.Saved[key]
		if defaults {
			value = item.Default
		} else if draft != nil {
			value = draft[key]
		}
		if item.Group != previous {
			lines = append(lines, "Line left", "Text "+quote(title(item.Group)))
			if item.Group == "wallpaper" && s.Effective["keep_wallpaper"] == true {
				lines = append(lines, "Line left", "Text "+quote(wallpaperRetentionHint))
			}
			previous = item.Group
		}
		lines = append(lines, "Line left", "Text "+quote(item.Description))
		if item.Type == "font" || item.Type == "desktop-font" || item.Type == "theme" {
			lines = append(lines, "InputHex "+key+" 24 x"+hex.EncodeToString([]byte(value.(string))))
		} else if item.Type == "time" || item.Type == "integer" {
			width := 5
			if item.Type == "integer" {
				width = 3
			}
			lines = append(lines, fmt.Sprintf("Input %s %d %s", key, width, quote(text(value))))
		} else {
			choices := []any{}
			for _, c := range item.Choices {
				choices = append(choices, c)
			}
			if item.Type == "boolean" {
				choices = []any{true, false}
			}
			lines = append(lines, "Selection "+key+" single")
			for _, choice := range choices {
				name := text(choice)
				caption := title(name)
				if b, ok := choice.(bool); ok {
					caption = "Off"
					if b {
						caption = "On"
					}
				}
				selected := "off"
				if text(choice) == text(value) {
					selected = "on"
				}
				lines = append(lines, "Choice "+key+"_"+name+" "+name+" "+selected+" "+quote(caption))
			}
		}
		if _, ok := s.Overrides[key]; ok {
			lines = append(lines,
				"Line left",
				"Text "+quote("Effective request: "+text(s.Effective[key])+" (module configuration override)"))
		}
	}
	if s.PersistenceError != nil {
		lines = append(lines, "Line left", "Text "+quote(*s.PersistenceError))
	}
	action := "SendToModule FvwmDesktop "
	fields := []string{}
	for _, key := range plan.Keys {
		item, _ := find(key)
		if item.Type == "font" || item.Type == "desktop-font" || item.Type == "theme" {
			fields = append(fields, "x$("+key+":Base64)")
		} else {
			fields = append(fields, "$("+key+")")
		}
	}
	arguments := token + " " + strings.Join(fields, " ")
	lines = append(lines,
		"Line left",
		`Text "Cancel or closing this window leaves preferences unchanged."`,
		"Line expand",
		`Button quit "Cancel" ^[`,
		"Command "+action+"cancel-settings "+token,
		`Button continue "Defaults (F2)" F2`,
		"Command "+action+"defaults-settings "+token,
		`Button continue "Apply (F3)" F3`,
		"Command "+action+"apply-settings "+arguments,
		fmt.Sprintf("Timeout %d %s \"\"",
			EditorSeconds*10,
			quote(action+"cancel-settings "+token)))
	if scope == "all" {
		lines = append(lines, "Line left")
		lines = append(lines, `Button continue "Session settings..." F8`, "Command "+action+"edit-settings group:session")
		lines = append(lines, `Button continue "Tray settings..." F9`, "Command "+action+"edit-settings group:tray")
		lines = append(lines, `Button continue "Desktop components..." F11`, "Command "+action+"edit-settings group:desktop")
		lines = append(lines, `Button continue "Application preferences..." F10`, "Command "+action+"edit-settings group:application")
	}
	if strings.HasPrefix(scope, "component:") {
		lines = append(lines, "Line left")
		for _, page := range []struct{ scope, caption, shortcut string }{
			{"component:defaults", "Defaults...", "F8"},
			{"component:launcher", "Launcher...", "F9"},
			{"component:forms", "Forms...", "F10"},
		} {
			if page.scope != scope {
				lines = append(lines, "Button continue "+quote(page.caption)+" "+page.shortcut,
					"Command "+action+"edit-settings "+page.scope)
			}
		}
	}

	for _, key := range plan.Keys {
		if PreviewKey(key) {
			lines = append(lines, "Line left",
				`Text "Preview one setting; other edits stay in the draft."`,
				`Button continue "Preview one setting (F5)" F5`,
				"Command "+action+"preview-choose-editor "+arguments)
			break
		}
	}
	plan.Lines = lines
	return plan, nil
}

func Menus(s Snapshot, scope string) ([]Menu, error) {
	query, err := Query(s, scope, true)
	if err != nil {
		return nil, err
	}
	keys, _ := Scope(scope)
	menus := []Menu{}
	rows := []Row{}
	for _, key := range keys {
		item := query[key].(map[string]any)
		name := "SlateSetting_" + key
		choices := []any{}
		setting, _ := find(key)
		for _, c := range setting.Choices {
			choices = append(choices, c)
		}
		if setting.Type == "boolean" {
			choices = []any{true, false}
		}
		options := []Row{{setting.Description,
			"Greyed"},
			{"Saved: " + text(s.Saved[key]),
				"Greyed"},
			{"Source: " + text(item["source"]),
				"Greyed"}}
		if resolution, ok := item["resolution"].(string); ok {
			options = append(options, Row{"Selection: " + text(item["resolved"]) + " (" + resolution + ")", "Greyed"})
		}
		if item["runtime_constraint"] == "wallpaper-retained" {
			options = append(options, Row{wallpaperRetentionHint, "Greyed"})
		}
		if item["runtime_constraint"] == "high-contrast" {
			options = append(options, Row{highContrastHint, "Greyed"})
		}
		if len(choices) > 0 {
			for _, value := range choices {
				options = append(options,
					Row{text(value),
						"SendToModule FvwmDesktop set " + key + " " + text(value)})
			}
		} else if setting.Type == "integer" || setting.Type == "font" || setting.Type == "desktop-font" || setting.Type == "theme" {
			options = append(options,
				Row{"Edit saved value...",
					"SendToModule FvwmDesktop edit-settings " + key})
		} else {
			options = append(options, Row{"Edit schedule...", "SendToModule FvwmDesktop schedule"})
		}
		if PreviewKey(key) {
			options = append(options, Row{PreviewReason(key), "Greyed"})
			previewChoices := choices
			if key == "launcher_opacity" {
				previewChoices = []any{70, 85, 94, 100}
			}
			for _, choice := range previewChoices {
				options = append(options, Row{"Preview " + title(text(choice)) + "...",
					"SendToModule FvwmDesktop preview-resource " + s.Instance + " " + key + " " + text(choice)})
			}
		} else {
			options = append(options, Row{PreviewReason(key), "Greyed"})
		}
		options = append(options, Row{"Reset this setting", "SendToModule FvwmDesktop reset " + key})
		menus = append(menus, Menu{Name: name, Title: key, Rows: options})
		caption := key + ": " + text(s.Effective[key])
		if item["runtime_constraint"] == "high-contrast" {
			caption = key + ": " + text(item["resolved"]) + " (high contrast; requested " + text(s.Effective[key]) + ")"
		}
		rows = append(rows, Row{caption, "Popup " + name})
	}
	opacity := []Row{}
	if s.Effective["contrast"] == "high" {
		opacity = append(opacity, Row{"Opacity preview is unavailable in high contrast.", "Greyed"})
	}
	for _, n := range []int{70, 85, 94, 100} {
		if s.Effective["contrast"] == "high" {
			break
		}
		opacity = append(opacity,
			Row{fmt.Sprint(n) + "%",
				"SendToModule FvwmDesktop preview-setting " + s.Instance + " " + fmt.Sprint(n)})
	}
	menus = append(menus, Menu{Name: "SlateOpacityPreview", Title: "Runtime launcher opacity", Rows: opacity})
	if s.Effective["contrast"] == "normal" {
		rows = append(rows, Row{"Preview high contrast...",
			"SendToModule FvwmDesktop preview-contrast " + s.Instance})
	} else {
		rows = append(rows, Row{"High contrast is already active", "Greyed"})
	}
	rows = append(rows, Row{"Desktop components...", "SendToModule FvwmDesktop edit-settings group:desktop"})
	rows = append(rows, Row{"Application preferences...", "SendToModule FvwmDesktop edit-settings group:application"},
		Row{"Native: " + s.Native.Readiness + "; cursor resources: " + s.Native.ResourceState, "Greyed"},
		Row{"Retry native publication", "SendToModule FvwmDesktop retry-native-settings"})
	rows = append(rows,
		Row{"Preview launcher opacity...",
			"Popup SlateOpacityPreview"},
		Row{"",
			"Nop"},
		Row{"Edit saved preferences...",
			"SendToModule FvwmDesktop edit-settings " + scope},
		Row{"Reset " + scope,
			"SendToModule FvwmDesktop reset " + scope},
		Row{"Reload theme colors",
			"SendToModule FvwmDesktop reload-theme"},
		Row{"Reload saved settings",
			"SendToModule FvwmDesktop reload-settings"},
		Row{"Check local.config...",
			"SendToModule FvwmDesktop check-config"},
		Row{"Configuration inspector...", "SendToModule FvwmDesktop inspect all"},
		Row{"FVWM commands submitted; external Style/Colorset overrides are unobserved",
			"Greyed"})
	if s.PersistenceError != nil {
		rows = append(rows, Row{*s.PersistenceError, "Greyed"})
	}
	return append(menus, Menu{Name: "SlateSettings", Title: "Desktop settings", Rows: rows}), nil
}

func AppearanceMenu(settings Values) Menu {
	selected := func(caption, value string) string {
		if settings["palette"] == value || settings["appearance"] == value {
			return "* " + caption
		}
		return "  " + caption
	}
	rows := []Row{}
	for _, name := range registry[0].Choices {
		rows = append(rows,
			Row{selected(title(name),
				name),
				"SendToModule FvwmDesktop set palette " + name})
	}
	rows = append(rows, Row{"", "Nop"})
	for _, name := range []string{"light", "dark", "auto"} {
		rows = append(rows,
			Row{selected(title(name),
				name),
				"SendToModule FvwmDesktop set appearance " + name})
	}
	rows = append(rows,
		Row{"Day " + text(settings["day"]) + " / Night " + text(settings["night"]),
			"SendToModule FvwmDesktop schedule"})
	for _, pair := range [][2]string{{"transparency",
		"Transparency"},
		{"motion",
			"Motion"},
		{"keep_wallpaper",
			"Keep current wallpaper"}} {
		state := "  Off"
		if settings[pair[0]] == true {
			state = "  On"
		}
		if pair[0] == "transparency" && settings["contrast"] == "high" {
			state = "  Off (high contrast; requested " + text(settings[pair[0]]) + ")"
		}
		rows = append(rows, Row{pair[1] + state, "SendToModule FvwmDesktop toggle " + pair[0]})
	}
	menu := NewLocalizedMenu("SlateAppearance", MenuMessage("Appearance"))
	menu.Rows = rows
	menu.AddMessage(MenuMessage("Configuration inspector..."), "SendToModule FvwmDesktop inspect all")
	menu.AddMessage(MenuMessage("Refresh application list"), "SendToModule FvwmDesktop discover")
	menu.AddMessage(MenuMessage("Desktop settings..."), "SendToModule FvwmDesktop settings")
	menu.AddMessage(MenuMessage("Edit saved preferences..."), "SendToModule FvwmDesktop edit-settings")
	menu.AddMessage(MenuMessage("Desktop components..."), "SendToModule FvwmDesktop edit-settings group:desktop")
	menu.AddMessage(MenuMessage("Application preferences..."), "SendToModule FvwmDesktop edit-settings group:application")
	menu.AddMessage(MenuMessage("Tray settings..."), "SendToModule FvwmDesktop edit-settings group:tray")
	menu.Rows = append(menu.Rows, Row{"", "Nop"})
	for _, contrast := range []string{"normal", "high"} {
		caption := "  " + title(contrast) + " contrast"
		if settings["contrast"] == contrast {
			caption = "* " + title(contrast) + " contrast"
		}
		menu.Rows = append(menu.Rows, Row{caption, "SendToModule FvwmDesktop set contrast " + contrast})
	}
	if settings["contrast"] == "high" {
		menu.Rows = append(menu.Rows, Row{highContrastHint, "Greyed"})
	}
	return menu
}

func Schedule(settings Values) []string {
	return []string{`Title "Day / night schedule"`,
		"Line left",
		`Text "Day starts (HH:MM)"`,
		"Input day 5 " + quote(text(settings["day"])),
		"Line left",
		`Text "Night starts (HH:MM)"`,
		"Input night 5 " + quote(text(settings["night"])),
		"Line expand",
		`Button quit "Save" ^M`,
		"Command SendToModule FvwmDesktop times $(day) $(night)",
		`Button quit "Cancel" ^[`,
		"Command Nop"}
}

func Preview(instance, view string, opacity int, saved bool) ([]string, error) {
	if _, err := identity(instance); err != nil {
		return nil, err
	}
	if len(view) != 16 {
		return nil, errors.New("Invalid preview view")
	}
	if _, err := identity(view + view); err != nil {
		return nil, err
	}
	if opacity < 0 || opacity > 100 {
		return nil, errors.New("Invalid menu opacity")
	}
	callback := "Command SendToModule FvwmDesktop preview-control " + instance + " " + view
	suffix := "% (runtime only)"
	hint := "Preferences stay unchanged. Theme updates or restart replace it."
	if saved {
		suffix = "%"
		hint = "Keep is runtime only. Keep and save writes this preference."
	}
	lines := []string{`Title "Preview menu opacity"`,
		"Colorset 2",
		"ItemColorset 12",
		"Line left",
		`Text "Launcher opacity: ` + fmt.Sprint(opacity) + suffix + `"`,
		"Line left",
		`Text "Keep or revert within 15 seconds."`,
		"Line left",
		`Text "Close the window to let the deadline restore the old value."`,
		"Line left",
		"Text " + quote(hint),
		"Line expand",
		`Button continue "Revert" ^[`,
		callback + " revert",
		`Button continue "Keep current value" F1`,
		callback + " confirm"}
	if saved {
		lines = append(lines, `Button continue "Keep and save (F2)" F2`, callback+" save")
	}
	// This independent native consumer timer never confirms or commits a file.
	return append(lines, `Timeout 160 Nop ""`), nil
}

// ContrastPreview shares the existing view/cookie validation and native timer.
// Contrast has no separate runtime-only confirmation control: Save first asks
// the core to confirm its resource lease, then attempts the preference write.
func ContrastPreview(instance, view string) ([]string, error) {
	if _, err := Preview(instance, view, 100, true); err != nil {
		return nil, err
	}
	callback := "Command SendToModule FvwmDesktop preview-control " + instance + " " + view
	return []string{`Title "Preview high contrast"`,
		"Colorset 2", "ItemColorset 12", "Line left",
		`Text "High contrast preview is active for 15 seconds."`,
		"Line left", "Text " + quote(highContrastHint),
		"Line left", `Text "Save keeps high contrast and saves only contrast."`,
		"Line left", `Text "Cancel or expiry restores the previous resources."`,
		"Line expand", `Button continue "Cancel" ^[`, callback + " revert",
		`Button continue "Save" ^M`, callback + " save",
		`Timeout 160 Nop ""`}, nil
}

// ResourcePreview describes one typed resource candidate. The callback carries
// actor/view identities only; native preparation may refuse missing ownership.
func ResourcePreview(instance, view, key string, value any) ([]string, error) {
	if !PreviewKey(key) {
		return nil, errors.New("Invalid resource preview setting")
	}
	if _, err := PreviewValueFor(key, value); err != nil {
		return nil, err
	}
	if _, err := Preview(instance, view, 100, true); err != nil {
		return nil, err
	}
	callback := "Command SendToModule FvwmDesktop preview-control " + instance + " " + view
	return []string{"Title " + quote("Preview "+key),
		"Colorset 2", "ItemColorset 12", "Line left",
		"Text " + quote(title(key)+" preview is active for 15 seconds."),
		"Line left", "Text " + quote("Candidate: "+title(text(value))+". Other edits stay in the draft."),
		"Line left", "Text " + quote("Save keeps this runtime choice and saves only "+key+"."),
		"Line left", `Text "Cancel or expiry restores the previous resources."`,
		"Line expand", `Button continue "Cancel" ^[`, callback + " revert",
		`Button continue "Save" ^M`, callback + " save", `Timeout 160 Nop ""`}, nil
}
