// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package desktopcontroller

import (
	"strings"
	"testing"
)

func TestPreviewFocusPolicyPrecedesLeaseAndPreservesUserOverride(t *testing.T) {
	for _, kind := range []string{"opacity", "resource"} {
		t.Run(kind, func(t *testing.T) {
			d, commands := fixture(t)
			if err := d.theme(true); err != nil {
				t.Fatal(err)
			}
			start := func() error {
				if kind == "resource" {
					return d.preview.startContrast(nil)
				}
				return d.preview.start(63, true, nil)
			}
			*commands = nil
			if err := start(); err != nil {
				t.Fatal(err)
			}
			alias := "SlatePreview-" + d.instance
			policy := "Style " + alias + " FPGrabFocus, FPReleaseFocus"
			if len(*commands) != 2 || (*commands)[0] != policy ||
				!strings.HasPrefix((*commands)[1], "Send_Query ") ||
				!strings.HasSuffix((*commands)[1], " appearance 0 8 -") {
				t.Fatal("preview focus policy must precede appearance inspection", *commands)
			}
			*commands = nil
			if kind == "resource" {
				activateContrastReplies(t, d)
			} else {
				replyTo(&d.preview, success(values{"generation": strings.Repeat("a", 48)}))
				replyTo(&d.preview, success(values{"scope": "menu-opacity", "state": "active",
					"generation": strings.Repeat("b", 48), "lease": strings.Repeat("c", 48)}))
			}
			if d.preview.control == nil || d.preview.control.lease == "" {
				t.Fatal("preview never became active")
			}
			if !strings.Contains(strings.Join(*commands, "\n"), "Module FvwmForm "+alias) {
				t.Fatal("active preview did not show its Form")
			}
			assertNoStyle := func() {
				t.Helper()
				for _, command := range *commands {
					if strings.HasPrefix(command, "Style ") {
						t.Fatal("preview changed style after appearance inspection", command)
					}
				}
			}
			assertNoStyle()
			// A user's later policy remains authoritative across display and reopen.
			d.emit("Style " + alias + " !FPGrabFocus, !FPReleaseFocus")
			*commands = nil
			if err := d.preview.show(); err != nil {
				t.Fatal(err)
			}
			if err := d.preview.action(d.preview.control.view, "revert"); err != nil {
				t.Fatal(err)
			}
			if kind == "resource" {
				contrastReply(&d.preview, contrastResult("terminal", "reverted", "restored"))
			} else {
				replyTo(&d.preview, success(values{"scope": "menu-opacity", "state": "reverted"}))
			}
			if d.preview.control != nil || d.preview.blocked {
				t.Fatal("cancel did not retire the preview cleanly")
			}
			if err := start(); err != nil {
				t.Fatal(err)
			}
			assertNoStyle()
		})
	}
}
