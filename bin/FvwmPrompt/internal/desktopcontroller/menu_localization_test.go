// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package desktopcontroller

import (
	"encoding/json"
	"reflect"
	"strings"
	"testing"

	"github.com/fvwmorg/FvwmPrompt/internal/desktopsettings"
)

func TestMenuLocalizationKeepsDataAndActionsSeparate(t *testing.T) {
	d, commands := fixture(t)
	menu := desktopsettings.NewLocalizedMenu("LocaleProbe", desktopsettings.MenuMessage("Applications"))
	menu.Rows = append(menu.Rows, desktopsettings.Row{"Applications", "Exec literal-application"})
	menu.AddMessage(desktopsettings.MenuMessage("Applications"), "Popup FixedSubmenu")
	menu.AddMessage(desktopsettings.MenuMessage("Application discovery pending"), "Greyed")
	menu.Rows = append(menu.Rows, desktopsettings.Row{"Application discovery pending", "Greyed"})
	before := len(*commands)
	d.menu(menu)
	want := []string{
		"DestroyMenu recreate LocaleProbe",
		`AddToMenuLocalized LocaleProbe normal "Applications" Title`,
		`AddToMenu LocaleProbe "Applications" Exec literal-application`,
		`AddToMenuLocalized LocaleProbe normal "Applications" Popup FixedSubmenu`,
		`AddToMenuLocalized LocaleProbe greyed "Application discovery pending"`,
		`AddToMenu LocaleProbe Greyed "Application discovery pending"`,
	}
	if got := (*commands)[before:]; !reflect.DeepEqual(got, want) {
		t.Fatalf("mixed menu commands = %#v, want %#v", got, want)
	}
	literal := menu
	literal.LocalizedTitle, literal.LocalizedRows = false, nil
	if menuRevision(menu) == menuRevision(literal) {
		t.Fatal("retained menu identity omitted localization metadata")
	}
	data, err := json.Marshal(literal)
	if err != nil || strings.Contains(string(data), "localized_") {
		t.Fatal("ordinary menu JSON gained localization fields", string(data), err)
	}
}

func TestLiveLauncherKeepsApplicationNamesLiteral(t *testing.T) {
	d, commands := fixture(t)
	before := len(*commands)
	collectMenu(t, d, "apps", appResult("Applications"))
	text := strings.Join((*commands)[before:], "\n")
	for _, want := range []string{
		`AddToMenuLocalized SlateLauncherMenu normal "Applications" Title`,
		`AddToMenu SlateLauncherMenu "Applications" SendToModule FvwmDesktop launch-bound `,
		`AddToMenuLocalized SlateLauncherMenu normal "Terminal" SendToModule FvwmDesktop terminal`,
	} {
		if !strings.Contains(text, want) {
			t.Fatal("missing fixed/data launcher projection", want, text)
		}
	}
	before = len(*commands)
	d.appBinding.lost = true
	d.applicationMenu(nil)
	text = strings.Join((*commands)[before:], "\n")
	for _, want := range []string{
		`AddToMenuLocalized SlateLauncherMenu greyed "Application discovery unavailable; discover again"`,
		`AddToMenu SlateLauncherMenu Greyed "Applications"`,
	} {
		if !strings.Contains(text, want) {
			t.Fatal("lost launcher changed data ownership", want, text)
		}
	}
	collectMenu(t, d, "apps", appResult("Applications"))
	before = len(*commands)
	query := "No matching applications"
	d.applicationMenu(&query)
	text = strings.Join((*commands)[before:], "\n")
	if !strings.Contains(text, `AddToMenu SlateSearchResults "Search: No matching applications" Title`) ||
		!strings.Contains(text, `AddToMenuLocalized SlateSearchResults greyed "No matching applications"`) {
		t.Fatal("search input and fixed empty-state label were conflated", text)
	}
}

func TestLiveSystemAndAppearanceMenuLocalization(t *testing.T) {
	d, commands := fixture(t)
	before := len(*commands)
	collectMenu(t, d, "status", statusResult("Sound"))
	d.menu(desktopsettings.AppearanceMenu(d.effective))
	text := strings.Join((*commands)[before:], "\n")
	for _, want := range []string{
		`AddToMenu SlateSystem "Network: Sound" SendToModule FvwmDesktop network`,
		`AddToMenuLocalized SlateSystem normal "Sound" Popup SlateSound`,
		`AddToMenuLocalized SlateSound normal "Sound" Title`,
		`AddToMenuLocalized SlateSession normal "Session" Title`,
		`AddToMenuLocalized SlateSession normal "Log out..." SendToModule FvwmDesktop confirm logout`,
		`AddToMenu SlateSession "Poweroff: native request; permission unknown" SendToModule FvwmDesktop confirm poweroff`,
		`AddToMenuLocalized SlateAppearance normal "Appearance" Title`,
		`AddToMenuLocalized SlateAppearance normal "Desktop settings..." SendToModule FvwmDesktop settings`,
	} {
		if !strings.Contains(text, want) {
			t.Fatal("missing fixed/data menu projection", want, text)
		}
	}
}
