package main

import (
	"bytes"
	"image"
	"image/color"
	"image/png"
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/charmbracelet/x/ansi"
	"github.com/charmbracelet/x/ansi/kitty"
	"github.com/charmbracelet/x/term"
)

func imageFixture(t *testing.T) string {
	t.Helper()
	file, err := os.Create(filepath.Join(t.TempDir(), "image.png"))
	if err != nil {
		t.Fatal(err)
	}
	img := image.NewNRGBA(image.Rect(0, 0, 8, 8))
	img.Set(0, 0, color.NRGBA{255, 0, 0, 255})
	if err := png.Encode(file, img); err != nil {
		t.Fatal(err)
	}
	if err := file.Close(); err != nil {
		t.Fatal(err)
	}
	return file.Name()
}

func TestImageUploadLayoutAndCleanup(t *testing.T) {
	picture, err := readSessionImage(imageFixture(t), 1000)
	if err != nil {
		t.Fatal(err)
	}
	for _, part := range []string{"i=1000", "U=1", "a=T", "f=100"} {
		if !strings.Contains(picture.transmit, part) {
			t.Fatalf("missing graphics parameter %s", part)
		}
	}
	rows := strings.Split(picture.view(), "\n")
	if len(rows) != imageRows {
		t.Fatalf("wrong row count %d", len(rows))
	}
	for _, row := range rows {
		if ansi.StringWidth(row) != imageColumns {
			t.Fatalf("placeholder width: %d", ansi.StringWidth(row))
		}
	}
	var buffer bytes.Buffer
	output := &imageOutput{ReadWriteCloser: bufferTerminal{&buffer}, images: map[string]*sessionImage{"test": picture}}
	enter := "\x1b[?1049h"
	if _, err := output.Write([]byte(enter)); err != nil {
		t.Fatal(err)
	}
	if buffer.String() != enter+picture.transmit {
		t.Fatal("image not uploaded after entering alternate screen")
	}
	buffer.Reset()
	output.Write([]byte("frame"))
	if buffer.String() != "frame" {
		t.Fatal("image retransmitted on ordinary frame")
	}
	buffer.Reset()
	output.Write([]byte("\x1b[?1049l"))
	if !strings.Contains(buffer.String(), "d=I,i=1000") || strings.Contains(buffer.String(), "d=A") {
		t.Fatal("cleanup must target only the picker's image")
	}
}

func TestBadImagesAndFallback(t *testing.T) {
	path := filepath.Join(t.TempDir(), "bad.png")
	os.WriteFile(path, []byte("not an image"), 0600)
	if _, err := readSessionImage(path, 1000); err == nil {
		t.Fatal("accepted corrupt image")
	}
	t.Setenv("TERM_PROGRAM", "ghostty")
	t.Setenv("TMUX", "")
	t.Setenv("STY", "")
	if !graphicsSupported() {
		t.Fatal("Ghostty was not recognized")
	}
	t.Setenv("TMUX", "tmux")
	images, err := loadSessionImages(Config{Shells: []Shell{{Name: "test", Image: "/nonexistent"}}})
	if err != nil || len(images) != 0 {
		t.Fatal("unsupported terminal must skip images")
	}
	t.Setenv("TMUX", "")
	t.Setenv("TERM_PROGRAM", "")
	t.Setenv("TERM", "linux")
	if graphicsSupported() {
		t.Fatal("Linux console should use text fallback")
	}
}

func TestImageFollowsSelectedSessionAndHidesWhenSmall(t *testing.T) {
	picture, err := readSessionImage(imageFixture(t), 1000)
	if err != nil {
		t.Fatal(err)
	}
	m := initialModel(Config{Shells: []Shell{{Name: "Picture", Kind: "shell"}, {Name: "Plain", Kind: "shell"}}})
	m.width, m.height = 80, 30
	m.images = map[string]*sessionImage{"Picture": picture}
	if !strings.ContainsRune(m.View(), kitty.Placeholder) {
		t.Fatal("missing selected image")
	}
	m.cursor = 1
	if strings.ContainsRune(m.View(), kitty.Placeholder) {
		t.Fatal("previous image persisted after selection changed")
	}
	m.cursor = 0
	m.width = 30
	m.height = 10
	if strings.ContainsRune(m.View(), kitty.Placeholder) {
		t.Fatal("image should hide in a small terminal")
	}
}

type bufferTerminal struct{ *bytes.Buffer }

func (bufferTerminal) Close() error { return nil }

var _ term.File = (*imageOutput)(nil)

func TestOutputPreservesTerminalDescriptor(t *testing.T) {
	out := &imageOutput{ReadWriteCloser: os.Stdout}
	if out.Fd() != os.Stdout.Fd() {
		t.Fatal("terminal descriptor lost")
	}
}
