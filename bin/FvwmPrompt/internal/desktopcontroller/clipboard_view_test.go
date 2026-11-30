// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package desktopcontroller

import (
	"context"
	"encoding/base64"
	"encoding/binary"
	"errors"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/fvwmorg/FvwmPrompt/internal/clipboard"
	"github.com/fvwmorg/FvwmPrompt/internal/sessionservice"
)

func clipboardViewCapabilities(t *testing.T) clipboard.Capabilities {
	t.Helper()
	limits, err := clipboard.DefaultTextLimits(4096)
	if err != nil {
		t.Fatal(err)
	}
	return clipboard.Capabilities{Version: clipboard.MetadataVersion, State: "ready", Reason: "ready", Epoch: 19,
		Mode: clipboard.Unlocked, Limits: &limits, SupportedActions: clipboard.MetadataActions,
		ProcessPrepared: true, RequiredStorage: "native-locked-closed", Format: "UTF8_STRING", XlibReplyMax: 32768}
}

func clipboardViewPage() clipboard.Page {
	return clipboard.Page{Version: clipboard.MetadataVersion, Epoch: 19, Offset: 0, Next: 16, Slots: 32, Result: clipboard.OK,
		Items: []clipboard.Descriptor{{Slot: 2, Ref: clipboard.Ref{Epoch: 19, Item: 101, Generation: 4}, Representation: 1, Length: 12, Deadline: 100},
			{Slot: 9, Ref: clipboard.Ref{Epoch: 19, Item: 102, Generation: 5}, Representation: 1, Length: 24, Deadline: 101, Pinned: true}}}
}

func clipboardViewReply() sessionservice.Reply {
	s := sessionSnapshot()
	return sessionservice.Reply{Version: sessionservice.Version, Generation: s.Generation, Operation: s.Operation, Status: s}
}

func clipboardFocusPacket(rows, focus int) string {
	data := make([]byte, 6+(rows+7)/8)
	binary.BigEndian.PutUint32(data, 1)
	binary.BigEndian.PutUint16(data[4:], uint16(focus))
	return "x" + base64.RawURLEncoding.EncodeToString(data)
}

func clipboardReadyView(t *testing.T, d *Controller) *clipboardMetadataView {
	t.Helper()
	caps, page, reply := clipboardViewCapabilities(t), clipboardViewPage(), clipboardViewReply()
	view := &clipboardMetadataView{id: "view", generation: reply.Generation, operation: reply.Operation,
		caps: &caps, page: &page, message: "Metadata snapshot"}
	d.clipboardView.view = view
	d.showClipboardView()
	return view
}

// Run one already admitted job synchronously in a policy test; production
// still executes through the bounded worker queue and event-loop completion.
func finishClipboardQueued(t *testing.T, d *Controller) {
	t.Helper()
	j := d.jobs[clipboardViewJob]
	if j == nil || !d.cancelQueued(clipboardViewJob) {
		t.Fatal("missing queued clipboard job", d.jobs)
	}
	value, err := j.run(d.ctx)
	d.finishClipboardView(job{key: clipboardViewJob, result: value, err: err})
}

func TestClipboardMetadataReadUsesOnlyValidatedPrivateMetadata(t *testing.T) {
	caps, page := clipboardViewCapabilities(t), clipboardViewPage()
	var calls []sessionservice.RequestMessage
	request := func(ctx context.Context, message sessionservice.RequestMessage) (sessionservice.Reply, error) {
		if _, ok := ctx.Deadline(); !ok {
			t.Fatal("unbounded clipboard request")
		}
		calls = append(calls, message)
		reply := clipboardViewReply()
		switch message.Verb {
		case "status":
		case "clipboard-status":
			reply.ClipboardCapabilities = &caps
		case "clipboard-list":
			reply.ClipboardPage = &page
		default:
			t.Fatal("read issued mutation", message)
		}
		return reply, nil
	}
	ctx, cancel := context.WithTimeout(context.Background(), time.Second)
	defer cancel()
	result, err := runClipboardMetadata(ctx, request, clipboardMetadataWork{})
	if err != nil || result.page == nil || !reflect.DeepEqual(result.page.Items, page.Items) || len(calls) != 3 {
		t.Fatal("metadata read failed", result, err, calls)
	}
	for _, call := range calls[1:] {
		if call.Generation != result.generation || call.Operation != result.operation || call.Validate() != nil {
			t.Fatal("request lost current session identity", call)
		}
	}
	if *calls[2].ClipboardPage != (clipboard.PageRequest{Epoch: 19, Offset: 0, Limit: 16}) {
		t.Fatal("page not bounded to configured slots", calls[2])
	}
	page.Items[0].Length = 1
	if result.page.Items[0].Length != 12 {
		t.Fatal("UI borrowed caller-owned metadata slice")
	}
}

func TestClipboardMetadataMutationFencesAndNoRetry(t *testing.T) {
	caps, page, status := clipboardViewCapabilities(t), clipboardViewPage(), clipboardViewReply()
	ref := page.Items[1].Ref
	for _, mode := range []string{"success", "changed-session", "changed-owner", "blocked", "uncertain", "refused"} {
		t.Run(mode, func(t *testing.T) {
			var verbs []string
			request := func(_ context.Context, message sessionservice.RequestMessage) (sessionservice.Reply, error) {
				verbs = append(verbs, message.Verb)
				reply, current := clipboardViewReply(), caps
				if mode == "changed-session" {
					reply.Generation, reply.Status.Generation = strings.Repeat("e", 32), strings.Repeat("e", 32)
				}
				if mode == "changed-owner" {
					current.Epoch++
				}
				if mode == "blocked" {
					current.State, current.Reason, current.Mode = "blocked", "locked", clipboard.Locked
				}
				switch message.Verb {
				case "clipboard-status":
					reply.ClipboardCapabilities = &current
				case "clipboard-list":
					reply.ClipboardPage = &page
				case "clipboard":
					if message.Clipboard == nil || message.Clipboard.Ref != ref || message.Clipboard.Value != 1 {
						t.Fatal("mutation used slot or different identity", message)
					}
					if mode == "uncertain" {
						return sessionservice.Reply{}, errors.New("private endpoint path must not reach UI")
					}
					ack := clipboard.Reply{Sequence: 7, Ref: clipboard.Ref{Epoch: 19}, Mode: clipboard.Unlocked}
					if mode == "refused" {
						ack.Result = clipboard.Stale
					}
					reply.Clipboard = &ack
				}
				return reply, nil
			}
			work := clipboardMetadataWork{generation: status.Generation, operation: status.Operation, epoch: 19,
				action: &clipboard.Request{Verb: clipboard.Pin, Ref: ref, Value: 1}}
			result, err := runClipboardMetadata(context.Background(), request, work)
			count := 0
			for _, verb := range verbs {
				if verb == "clipboard" {
					count++
				}
			}
			if mode == "success" {
				if err != nil || result.action == nil || result.action.Result != clipboard.OK || count != 1 || result.page == nil {
					t.Fatal(result, err, verbs)
				}
			} else if mode == "refused" {
				if err != nil || result.action == nil || result.action.Result != clipboard.Stale || result.page != nil || count != 1 {
					t.Fatal("refused mutation retried/refreshed", result, err, verbs)
				}
			} else if err == nil || count > 1 || mode != "uncertain" && count != 0 {
				t.Fatal("stale/uncertain mutation crossed fence", result, err, verbs)
			}
			if err != nil && strings.Contains(err.Error(), "private endpoint") {
				t.Fatal("transport details leaked into UI", err)
			}
		})
	}
}

func TestClipboardFocusPacketRejectsStaleAndOutOfRange(t *testing.T) {
	for _, rows := range []int{1, 2, 16} {
		for focus := 0; focus < rows; focus++ {
			if got, err := clipboardViewFocus(clipboardFocusPacket(rows, focus), rows); err != nil || got != focus {
				t.Fatal(rows, focus, got, err)
			}
		}
	}
	badGeneration := []byte{0, 0, 0, 2, 0, 0, 0}
	badPadding := []byte{0, 0, 0, 1, 0, 0, 128}
	for _, value := range []string{"", "x", "x!!!!", clipboardFocusPacket(2, 2),
		"x" + base64.RawURLEncoding.EncodeToString(badGeneration), "x" + base64.RawURLEncoding.EncodeToString(badPadding), strings.Repeat("x", 33)} {
		if _, err := clipboardViewFocus(value, 2); err == nil {
			t.Fatal("invalid focus admitted", value)
		}
	}
	for _, rows := range []int{0, 17} {
		if _, err := clipboardViewFocus(clipboardFocusPacket(1, 0), rows); err == nil {
			t.Fatal("invalid row bound admitted", rows)
		}
	}
}

func TestClipboardViewRefusalLateCompletionAndClearConfirmation(t *testing.T) {
	d, commands := fixture(t)
	view := clipboardReadyView(t, d)
	initial := view.token
	if err := d.clipboardControl(initial + " clear"); err != nil || !view.confirm || view.token == initial || d.clipboardView.work != nil {
		t.Fatal("clear did not require a fresh explicit confirmation", err)
	}
	if err := d.clipboardControl(initial + " confirm-clear"); err == nil || d.clipboardView.work != nil {
		t.Fatal("old clear callback admitted")
	}
	if err := d.clipboardControl(view.token + " cancel-clear"); err != nil || view.confirm || d.clipboardView.work != nil {
		t.Fatal("cancel clear submitted work", err)
	}
	before := len(*commands)
	if err := d.clipboardControl(view.token + " pin " + clipboardFocusPacket(2, 1)); err != nil {
		t.Fatal(err)
	}
	work := d.clipboardView.work
	if work == nil || work.action == nil || work.action.Ref.Item != 102 || view.page != nil || view.token == initial {
		t.Fatal("current focus/ref not captured or authority retained", work, view)
	}
	if strings.Contains(strings.Join((*commands)[before:], "\n"), `Button continue "Pin focused`) {
		t.Fatal("pending view still offers item actions")
	}
	if err := d.clipboardControl(initial + " remove " + clipboardFocusPacket(2, 0)); err == nil {
		t.Fatal("retired page callback admitted")
	}
	d.closeClipboardView()
	if d.clipboardView.work != nil || d.jobs[clipboardViewJob] != nil {
		t.Fatal("queued mutation survived close")
	}
	for _, queued := range d.queue {
		if queued.key == clipboardViewJob {
			t.Fatal("closed clipboard job retained in queue")
		}
	}
	if err := d.clipboardControl(view.token + " close"); err == nil {
		t.Fatal("closed view retained callback authority")
	}
	// A worker that was already running may return after a replacement view.
	cancelled := false
	d.clipboardView.work = &clipboardMetadataWork{view: view.id, cancel: func() { cancelled = true }}
	d.clipboardView.view = &clipboardMetadataView{id: "replacement", offset: 16}
	d.finishClipboardView(job{result: clipboardMetadataResult{caps: view.caps, page: &clipboard.Page{}}})
	if !cancelled || d.clipboardView.work == nil || d.clipboardView.work.view != "replacement" || d.clipboardView.view.page != nil {
		t.Fatal("late data published into replacement", d.clipboardView)
	}
}

func TestClipboardViewOnlyPresentsNumericMetadataAndAvailability(t *testing.T) {
	d, commands := fixture(t)
	view := clipboardReadyView(t, d)
	text := strings.Join(*commands, "\n")
	for _, want := range []string{"History metadata", "List history 72 8", "ListVersioned", "Item 101; representation 1; 12 bytes; unpinned", "clipboard-control", "Pin focused (F3)"} {
		if !strings.Contains(text, want) {
			t.Fatal("missing usable metadata UI", want, text)
		}
	}
	for _, state := range []string{"disabled", "blocked", "unavailable"} {
		view.page = nil
		view.caps = &clipboard.Capabilities{State: state, Reason: "locked"}
		view.message = clipboardMetadataMessage(clipboardMetadataResult{caps: view.caps})
		*commands = nil
		d.showClipboardView()
		text = strings.Join(*commands, "\n")
		if !strings.Contains(text, "Refresh (F5)") || !strings.Contains(text, "Close (Esc)") || strings.Contains(text, "Pin focused") || strings.Contains(text, "Clear history (F9)") {
			t.Fatal("unavailable metadata offers a mutation or hides recovery", state, text)
		}
	}
}

func TestClipboardViewViewportHasDedicatedFormLine(t *testing.T) {
	for _, state := range []string{"ready", "empty", "pending", "disabled", "blocked", "unavailable"} {
		t.Run(state, func(t *testing.T) {
			d, commands := fixture(t)
			view := clipboardReadyView(t, d)
			switch state {
			case "empty":
				view.page.Items = nil
				view.page.Complete = true
			case "pending":
				_, cancel := context.WithCancel(d.ctx)
				t.Cleanup(cancel)
				d.clipboardView.work = &clipboardMetadataWork{cancel: cancel}
			default:
				if state != "ready" {
					view.page = nil
					view.caps.State = state
				}
			}
			*commands = nil
			d.showClipboardView()

			// Form requires the viewport's List to be the only widget on
			// its Line, both when declared and after the full form is read.
			// Inspect emitted layout groups rather than source adjacency.
			var widgets []string
			viewport, viewports := false, 0
			checkLine := func() {
				if viewport && !reflect.DeepEqual(widgets, []string{"List"}) {
					t.Fatalf("viewport shares its Form Line: %v", widgets)
				}
				widgets, viewport = nil, false
			}
			for _, command := range *commands {
				line, ok := strings.CutPrefix(command, "*"+clipboardForm+": ")
				if !ok {
					continue
				}
				fields := strings.Fields(line)
				if len(fields) == 0 {
					continue
				}
				switch fields[0] {
				case "Line":
					checkLine()
				case "Text", "TextHex", "Input", "Selection", "Choice", "Button", "List", "Separator":
					widgets = append(widgets, fields[0])
				case "ListViewport":
					viewport = true
					viewports++
					if !reflect.DeepEqual(widgets, []string{"List"}) {
						t.Fatalf("viewport declared without a dedicated List: %v", widgets)
					}
				}
			}
			checkLine()
			if viewports != 1 {
				t.Fatalf("expected one metadata viewport, got %d", viewports)
			}
		})
	}
}

func TestClipboardViewReadOnlyLifecycleAndBoundedAdmission(t *testing.T) {
	d, commands := fixture(t)
	d.clipboardView.request = func(_ context.Context, message sessionservice.RequestMessage) (sessionservice.Reply, error) {
		reply := clipboardViewReply()
		if message.Verb == "clipboard-status" {
			caps := clipboard.DisabledCapabilities()
			reply.ClipboardCapabilities = &caps
		}
		return reply, nil
	}
	if err := d.openClipboardHistory(); err != nil {
		t.Fatal(err)
	}
	first := d.clipboardView.view.token
	finishClipboardQueued(t, d)
	view := d.clipboardView.view
	if view.caps == nil || view.caps.State != "disabled" || view.page != nil || view.token == first {
		t.Fatal("disabled owner not reported", view)
	}
	if err := d.clipboardControl(first + " refresh"); err == nil {
		t.Fatal("old pending callback still current")
	}
	if err := d.openClipboardHistory(); err != nil {
		t.Fatal(err)
	}
	finishClipboardQueued(t, d)
	policies := 0
	for _, command := range *commands {
		if command == "Style SlateClipboardForm FPGrabFocus, FPReleaseFocus" {
			policies++
		}
	}
	if policies != 1 {
		t.Fatal("owned focus policy repeatedly overrode user policy", policies)
	}
	d.closeClipboardView()
	for i := 0; i < 4; i++ {
		d.jobs[string(rune('a'+i))] = &job{}
	}
	if err := d.openClipboardHistory(); err == nil || d.clipboardView.work != nil {
		t.Fatal("full shared queue admitted unbounded clipboard work")
	}
}

func TestClipboardMetadataRejectsMalformedRepliesAndCancelledRead(t *testing.T) {
	for _, malformed := range []string{"session", "capabilities", "page-epoch", "page-size"} {
		t.Run(malformed, func(t *testing.T) {
			calls := 0
			request := func(_ context.Context, message sessionservice.RequestMessage) (sessionservice.Reply, error) {
				calls++
				reply := clipboardViewReply()
				if malformed == "session" {
					reply.Generation = "bad"
				}
				switch message.Verb {
				case "clipboard-status":
					caps := clipboardViewCapabilities(t)
					if malformed == "capabilities" {
						caps.Version++
					}
					reply.ClipboardCapabilities = &caps
				case "clipboard-list":
					page := clipboardViewPage()
					if malformed == "page-epoch" {
						page.Epoch++
					} else if malformed == "page-size" {
						for len(page.Items) <= clipboard.MaxPage {
							page.Items = append(page.Items, page.Items[0])
						}
					}
					reply.ClipboardPage = &page
				case "clipboard":
					t.Fatal("malformed read issued a mutation")
				}
				return reply, nil
			}
			result, err := runClipboardMetadata(context.Background(), request, clipboardMetadataWork{})
			if err == nil || result.page != nil || calls > 3 {
				t.Fatal("malformed metadata exposed", result, err, calls)
			}
		})
	}
	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	if _, err := runClipboardMetadata(ctx, func(context.Context, sessionservice.RequestMessage) (sessionservice.Reply, error) {
		t.Fatal("cancelled read reached endpoint")
		return sessionservice.Reply{}, nil
	}, clipboardMetadataWork{}); err == nil {
		t.Fatal("cancelled read reported success")
	}
}

func TestClipboardClearCapturesDisplayedEpochAndRetiresConfirmation(t *testing.T) {
	d, commands := fixture(t)
	view := clipboardReadyView(t, d)
	initial, page, caps := view.token, *view.page, *view.caps
	*commands = nil
	if err := d.clipboardControl(initial + " clear"); err != nil {
		t.Fatal(err)
	}
	confirmation := view.token
	text := strings.Join(*commands, "\n")
	if !strings.Contains(text, `Button continue "Clear history (F10)" F10`+"\n*"+clipboardForm+": Command SendToModule FvwmDesktop clipboard-control "+confirmation+" confirm-clear") {
		t.Fatal("clear confirmation requires a distinct F10 key", text)
	}
	for _, command := range *commands {
		if strings.HasPrefix(command, "*"+clipboardForm+": Button ") && strings.HasSuffix(command, " F9") {
			t.Fatal("opening key still activates a confirmation control", command)
		}
	}
	// Auto-repeat can deliver an old opening callback after replacement;
	// even a clear callback with the current token must not confirm it.
	for _, token := range []string{initial, confirmation, initial, confirmation} {
		if err := d.clipboardControl(token + " clear"); err == nil {
			t.Fatal("repeated opening callback accepted as confirmation")
		}
		if !view.confirm || view.token != confirmation || d.clipboardView.work != nil ||
			!reflect.DeepEqual(*view.page, page) || !reflect.DeepEqual(*view.caps, caps) {
			t.Fatal("repeated opening callback changed history or confirmation authority")
		}
	}
	if err := d.clipboardControl(confirmation + " confirm-clear"); err != nil {
		t.Fatal(err)
	}
	work := d.clipboardView.work
	if work == nil || work.action == nil || *work.action != (clipboard.Request{Verb: clipboard.Clear, Ref: clipboard.Ref{Epoch: 19}}) {
		t.Fatal("clear used a slot/new owner instead of displayed epoch", work)
	}
	if err := d.clipboardControl(confirmation + " confirm-clear"); err == nil {
		t.Fatal("duplicate confirmation retained authority")
	}
}
