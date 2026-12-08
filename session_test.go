package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	tea "github.com/charmbracelet/bubbletea"
)

func TestSessionConfig(t *testing.T) {
	for _, entry := range []Shell{
		{Name: "Shell", Kind: "shell"}, {Name: "Hyprland", Kind: "hyprland"}, {Name: "Legacy", Command: "ssh server"},
	} {
		if err := validateConfig(Config{Shells: []Shell{entry}}); err != nil {
			t.Fatal(err)
		}
	}
	for _, entry := range []Shell{
		{Name: "Empty"}, {Name: "Wrong", Kind: "vm"}, {Name: "Ambiguous", Kind: "shell", Command: "bash"},
	} {
		if err := validateConfig(Config{Shells: []Shell{entry}}); err == nil {
			t.Errorf("accepted invalid entry: %+v", entry)
		}
	}
}

func TestHyprlandConsoleGuard(t *testing.T) {
	for _, console := range []string{"/dev/tty1", "/dev/pts/2", "/dev/ttyS0", "/dev/tty0", "", "/dev/tty2extra"} {
		if hyprlandAllowed(console) {
			t.Errorf("accepted %q", console)
		}
	}
	for _, console := range []string{"/dev/tty2", "/dev/tty63"} {
		if !hyprlandAllowed(console) {
			t.Errorf("rejected %q", console)
		}
	}
}

func TestNoMatchesDoesNotExitAndBackspaceKeepsUTF8(t *testing.T) {
	m := initialModel(Config{Shells: []Shell{{Name: "Shell", Kind: "shell"}}})
	result, _ := m.Update(tea.KeyMsg{Type: tea.KeyRunes, Runes: []rune("åä")})
	m = result.(model)
	result, cmd := m.Update(tea.KeyMsg{Type: tea.KeyEnter})
	if cmd != nil || result.(model).selected != nil {
		t.Fatal("no matches exited picker")
	}
	result, _ = m.Update(tea.KeyMsg{Type: tea.KeyBackspace})
	if result.(model).query != "å" {
		t.Fatalf("query corrupted: %q", result.(model).query)
	}
}

func TestSessionCommandsAndChildStatus(t *testing.T) {
	t.Setenv("SHELL", "/bin/sh")
	cmd, err := sessionCommand(Shell{Kind: "shell"})
	if err != nil || strings.Join(cmd.Args, " ") != "/bin/sh -i" {
		t.Fatalf("wrong shell: %v %v", cmd, err)
	}
	if err := runSession(Shell{Name: "test", Command: `test "$SP_ACTIVE" = 1`}); err != nil {
		t.Fatal(err)
	}
	err = runSession(Shell{Name: "test", Command: "exit 23"})
	if err == nil || !strings.Contains(err.Error(), "23") {
		t.Fatalf("lost exit status: %v", err)
	}
}

func TestExplicitConfigIsNotOverwritten(t *testing.T) {
	original := configOverride
	defer func() { configOverride = original }()
	configOverride = t.TempDir() + "/config.yaml"
	content := []byte("shells:\n  - name: Existing\n    command: ssh server\n")
	if err := os.WriteFile(configOverride, content, 0600); err != nil {
		t.Fatal(err)
	}
	if err := createDefaultConfig(); err != nil {
		t.Fatal(err)
	}
	actual, _ := os.ReadFile(configOverride)
	if string(actual) != string(content) {
		t.Fatal("existing config overwritten")
	}
}

func TestHyprlandRefusesActiveOrUnknownGraphicalState(t *testing.T) {
	dir := t.TempDir()
	t.Setenv("PATH", dir)
	os.WriteFile(filepath.Join(dir, "Hyprland"), []byte("#!/bin/sh\nexit 0\n"), 0700)
	for _, code := range []string{"0", "1", "2"} {
		os.WriteFile(filepath.Join(dir, "uwsm"), []byte("#!/bin/sh\nexit "+code+"\n"), 0700)
		cmd, err := hyprlandCommand("/dev/tty2")
		if code == "1" {
			if err != nil || strings.Join(cmd.Args, " ") != "uwsm start -- hyprland.desktop" {
				t.Fatalf("valid start: %v %v", cmd, err)
			}
		} else if err == nil {
			t.Fatalf("unsafe start with graphical check status %s", code)
		}
	}
}
