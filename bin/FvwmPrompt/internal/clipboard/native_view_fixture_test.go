// Copyright (c) 2026 FVWM-X contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2, or any later version.
package clipboard_test

import (
	"context"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"net"
	"os"
	"path/filepath"
	"strconv"
	"sync"
	"testing"
	"time"

	"github.com/fvwmorg/FvwmPrompt/internal/clipboard"
	"github.com/fvwmorg/FvwmPrompt/internal/sessionservice"
)

// This private-X fixture is a typed session-protocol facade over the actual C
// owner, not a replacement session/locker implementation. Only this fixture's
// trusted parent seam changes State. No capture default or public unlock verb
// is enabled. Ready credentials stay in the private harness directory.
func TestNativeClipboardViewFixture(t *testing.T) {
	root, helper := os.Getenv("FVWM_TEST_CLIPBOARD_VIEW_ROOT"), os.Getenv("FVWM_TEST_NATIVE_CLIPBOARD")
	if root == "" || helper == "" {
		t.Skip("actual native metadata view joins the private-X checkpoint")
	}
	if os.Getenv("FVWM_TEST_PRIVATE_X") != "1" || !filepath.IsAbs(root) || !filepath.IsAbs(helper) {
		t.Fatal("fixture requires owned private X and absolute private paths")
	}
	st, err := os.Stat(root)
	if err != nil || !st.IsDir() || st.Mode().Perm()&0077 != 0 {
		t.Fatal("fixture directory must already be private")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 180*time.Second)
	defer cancel()
	limits, err := clipboard.DefaultTextLimits(uint64(os.Getpagesize()))
	if err != nil {
		t.Fatal(err)
	}
	const epoch = 73
	owner, err := clipboard.Start(clipboard.Config{Path: helper, Epoch: epoch,
		Items: limits.Items, Bytes: limits.PerItem, Total: limits.Total,
		Mapped: limits.Mapped, Locked: limits.Locked, LifetimeMilliseconds: limits.Lifetime}, os.Environ())
	if err != nil {
		t.Fatal(err)
	}
	defer func() {
		owner.Close()
		end, stop := context.WithTimeout(context.Background(), 5*time.Second)
		defer stop()
		facts, err := owner.Wait(end)
		if err != nil || !facts.Reaped || !facts.Clean {
			t.Errorf("native fixture terminal %+v %v", facts, err)
		}
	}()
	var native sync.Mutex
	state := func(mode uint64) (clipboard.Reply, error) {
		native.Lock()
		defer native.Unlock()
		call, stop := context.WithTimeout(ctx, 3*time.Second)
		defer stop()
		return owner.Call(call, clipboard.Request{Verb: clipboard.State, Ref: clipboard.Ref{Epoch: epoch}, Value: mode})
	}
	if reply, err := state(clipboard.Unlocked); err != nil || reply.Result != clipboard.OK || reply.Mode != clipboard.Unlocked {
		t.Fatalf("fixture unlock %+v %v", reply, err)
	}
	randomID := func(bytes int) string {
		value := make([]byte, bytes)
		if _, err := rand.Read(value); err != nil {
			t.Fatal(err)
		}
		return hex.EncodeToString(value)
	}
	generation, operation, capability := randomID(16), randomID(16), randomID(32)
	status := sessionservice.Snapshot{Version: sessionservice.Version,
		Generation: generation, Operation: operation, Config: sessionservice.Defaults(), ActiveBusPolicy: "off",
		Power:  sessionservice.PowerObservation{Provider: "portable", Generation: generation, State: "unavailable"},
		Locker: sessionservice.LockerObservation{Generation: generation, State: "unavailable"}}
	for _, id := range []string{"core", "scan", "bus", "notifications", "applications"} {
		status.Items = append(status.Items, sessionservice.Item{ID: id, State: "unavailable", Ownership: "none"})
	}
	for _, action := range []string{"poweroff", "reboot", "suspend"} {
		status.Power.Capabilities = append(status.Power.Capabilities, sessionservice.PowerCapability{Action: action, Permission: "na"})
	}
	if err := status.Validate(); err != nil {
		t.Fatal(err)
	}
	endpoint := filepath.Join(root, "owner.sock")
	if _, err := os.Lstat(endpoint); !errors.Is(err, os.ErrNotExist) {
		t.Fatal("fixture endpoint already exists or is inaccessible")
	}
	listener, err := net.ListenUnix("unix", &net.UnixAddr{Name: endpoint, Net: "unix"})
	if err != nil {
		t.Fatal(err)
	}
	defer listener.Close()
	if err := os.Chmod(endpoint, 0600); err != nil {
		t.Fatal(err)
	}
	requests, err := os.OpenFile(filepath.Join(root, "requests.jsonl"), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		t.Fatal(err)
	}
	defer requests.Close()
	requestCount := 0
	serveErrors, finished := make(chan error, 1), make(chan struct{})
	defer func() { cancel(); listener.Close(); <-finished }()
	go func() {
		defer close(finished)
		for ctx.Err() == nil {
			_ = listener.SetDeadline(time.Now().Add(100 * time.Millisecond))
			connection, err := listener.AcceptUnix()
			if err != nil {
				if failure, ok := err.(net.Error); ok && failure.Timeout() {
					continue
				}
				if ctx.Err() == nil {
					serveErrors <- err
				}
				return
			}
			func() {
				defer connection.Close()
				_ = connection.SetDeadline(time.Now().Add(4 * time.Second))
				envelope, err := sessionservice.ReadRequest(connection)
				if err != nil || envelope.Capability != capability {
					return
				}
				if requestCount == 2048 {
					serveErrors <- errors.New("fixture request log bound exceeded")
					return
				}
				// Only numeric clipboard metadata crosses this diagnostic seam.
				// Never retain an envelope capability or selection content.
				requestCount++
				if err := json.NewEncoder(requests).Encode(struct {
					Verb      string                 `json:"verb"`
					Clipboard *clipboard.Request     `json:"clipboard,omitempty"`
					Page      *clipboard.PageRequest `json:"clipboard_page,omitempty"`
				}{envelope.Request.Verb, envelope.Request.Clipboard, envelope.Request.ClipboardPage}); err != nil {
					serveErrors <- err
					return
				}
				request := envelope.Request
				reply := sessionservice.Reply{Version: sessionservice.Version, Generation: generation,
					Operation: operation, Outcome: "ready", Status: status}
				if request.Verb != "status" && (request.Generation != generation || request.Operation != operation) {
					reply.Error = "Stale fixture session identity"
				} else {
					call, stop := context.WithTimeout(ctx, 3*time.Second)
					defer stop()
					native.Lock()
					switch request.Verb {
					case "status":
					case "clipboard-status":
						caps := owner.Capabilities(call)
						reply.ClipboardCapabilities = &caps
					case "clipboard-list":
						page, failure := owner.Page(call, *request.ClipboardPage)
						if failure != nil {
							reply.Error = "Native fixture metadata page failed"
						} else {
							reply.ClipboardPage = &page
						}
					case "clipboard":
						value, failure := owner.Call(call, *request.Clipboard)
						if failure != nil {
							reply.Error = "Native fixture metadata action failed"
						} else {
							reply.Clipboard = &value
						}
					default:
						reply.Error = "Unrelated session operation unavailable in fixture"
					}
					native.Unlock()
				}
				_ = sessionservice.WriteReply(connection, reply)
			}()
		}
	}()
	writeJSON := func(name string, value any) {
		data, err := json.Marshal(value)
		if err != nil {
			t.Fatal(err)
		}
		temporary := filepath.Join(root, name+".tmp")
		if err := os.WriteFile(temporary, data, 0600); err != nil {
			t.Fatal(err)
		}
		if err := os.Rename(temporary, filepath.Join(root, name)); err != nil {
			t.Fatal(err)
		}
	}
	writeJSON("ready.json", map[string]any{"epoch": epoch, "generation": generation,
		"operation": operation, "scope": "typed fixture facade over actual C owner; not session lifecycle or locker evidence",
		"environment": map[string]string{sessionservice.SocketEnvironment: endpoint, sessionservice.CapabilityEnvironment: capability}})
	ticker := time.NewTicker(20 * time.Millisecond)
	defer ticker.Stop()
	var serial uint64
	for {
		select {
		case err := <-serveErrors:
			t.Fatal(err)
		case <-ctx.Done():
			t.Fatal("native view fixture deadline expired")
		case <-ticker.C:
			data, err := os.ReadFile(filepath.Join(root, "control.json"))
			if errors.Is(err, os.ErrNotExist) {
				continue
			}
			if err != nil || len(data) > 1024 {
				t.Fatal("invalid fixture control")
			}
			var control struct {
				Serial    uint64 `json:"serial"`
				Operation string `json:"operation"`
			}
			if json.Unmarshal(data, &control) != nil || control.Serial == 0 {
				t.Fatal("malformed fixture control")
			}
			if control.Serial <= serial {
				continue
			}
			serial = control.Serial
			if control.Operation == "stop" {
				writeJSON("control-result-"+strconv.FormatUint(serial, 10)+".json", map[string]any{"serial": serial, "operation": "stop", "success": true})
				return
			}
			var reply clipboard.Reply
			if control.Operation == "lock" || control.Operation == "unlock" {
				mode := uint64(clipboard.Locked)
				if control.Operation == "unlock" {
					mode = clipboard.Unlocked
				}
				reply, err = state(mode)
			} else if control.Operation == "clear" {
				native.Lock()
				reply, err = owner.Call(ctx, clipboard.Request{Verb: clipboard.Clear, Ref: clipboard.Ref{Epoch: epoch}})
				native.Unlock()
			} else {
				t.Fatal("unknown fixture control")
			}
			if err != nil {
				t.Fatal(err)
			}
			writeJSON("control-result-"+strconv.FormatUint(serial, 10)+".json", map[string]any{"serial": serial, "operation": control.Operation,
				"success": reply.Result == clipboard.OK, "mode": reply.Mode})
		}
	}
}
