package main

import (
	"context"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"regexp"
	"strings"
	"time"
)

var virtualConsole = regexp.MustCompile(`^/dev/tty[1-9][0-9]*$`)

func hyprlandAllowed(console string) bool {
	return virtualConsole.MatchString(console) && console != "/dev/tty1"
}

func sessionCommand(entry Shell) (*exec.Cmd, error) {
	shell := os.Getenv("SHELL")
	if shell == "" {
		shell = "/bin/sh"
	}
	switch entry.Kind {
	case "shell":
		return exec.Command(shell, "-i"), nil
	case "hyprland":
		console, _ := os.Readlink("/proc/self/fd/0")
		return hyprlandCommand(console)
	default:
		return exec.Command(shell, "-c", entry.Command), nil
	}
}

func runSession(entry Shell) error {
	cmd, err := sessionCommand(entry)
	if err != nil {
		return err
	}
	cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
	// A child shell must not re-enter a future login-shell picker hook.
	for _, value := range os.Environ() {
		if !strings.HasPrefix(value, "SP_ACTIVE=") {
			cmd.Env = append(cmd.Env, value)
		}
	}
	cmd.Env = append(cmd.Env, "SP_ACTIVE=1")
	// The foreground child receives Ctrl-C. Keep the picker alive until it exits.
	interrupts := make(chan os.Signal, 1)
	signal.Notify(interrupts, os.Interrupt)
	defer signal.Stop(interrupts)
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("%s: %w", entry.Name, err)
	}
	return nil
}

func hyprlandCommand(console string) (*exec.Cmd, error) {
	if !hyprlandAllowed(console) {
		return nil, fmt.Errorf("Hyprland needs a local virtual console other than tty1")
	}
	if _, err := exec.LookPath("Hyprland"); err != nil {
		return nil, fmt.Errorf("Hyprland is not installed")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	check := exec.CommandContext(ctx, "uwsm", "check", "is-active")
	if err := check.Run(); err == nil {
		return nil, fmt.Errorf("a graphical session is already running")
	} else if exit, ok := err.(*exec.ExitError); !ok || exit.ExitCode() != 1 {
		return nil, fmt.Errorf("could not check graphical session: %w", err)
	}
	return exec.Command("uwsm", "start", "--", "hyprland.desktop"), nil
}
