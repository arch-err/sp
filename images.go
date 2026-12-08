package main

import (
	"bytes"
	"fmt"
	"image"
	_ "image/gif"
	_ "image/jpeg"
	_ "image/png"
	"io"
	"os"
	"path/filepath"
	"strings"

	"github.com/charmbracelet/x/ansi"
	"github.com/charmbracelet/x/ansi/kitty"
)

const imageColumns, imageRows = 24, 8

type sessionImage struct {
	id       int
	transmit string
}

func graphicsSupported() bool {
	if os.Getenv("TMUX") != "" || os.Getenv("STY") != "" {
		return false
	}
	return os.Getenv("TERM_PROGRAM") == "ghostty" || os.Getenv("TERM") == "xterm-ghostty" || os.Getenv("TERM") == "xterm-kitty"
}

func loadSessionImages(config Config) (map[string]*sessionImage, error) {
	images := make(map[string]*sessionImage)
	if !graphicsSupported() {
		return images, nil
	}
	for i, entry := range config.Shells {
		if entry.Image == "" {
			continue
		}
		path := entry.Image
		if strings.HasPrefix(path, "~/") {
			home, err := os.UserHomeDir()
			if err != nil {
				return nil, err
			}
			path = filepath.Join(home, path[2:])
		} else if !filepath.IsAbs(path) {
			path = filepath.Join(filepath.Dir(getConfigPath()), path)
		}
		picture, err := readSessionImage(path, 1000+i)
		if err != nil {
			return nil, fmt.Errorf("%s: %w", entry.Name, err)
		}
		images[entry.Name] = picture
	}
	return images, nil
}

func readSessionImage(path string, id int) (*sessionImage, error) {
	file, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer file.Close()
	stat, err := file.Stat()
	if err != nil {
		return nil, err
	}
	if !stat.Mode().IsRegular() || stat.Size() > 16<<20 {
		return nil, fmt.Errorf("image must be a regular file under 16 MiB")
	}
	size, _, err := image.DecodeConfig(file)
	if err != nil {
		return nil, err
	}
	if size.Width <= 0 || size.Height <= 0 || int64(size.Width)*int64(size.Height) > 16_000_000 {
		return nil, fmt.Errorf("image exceeds 16 million pixels")
	}
	if _, err := file.Seek(0, io.SeekStart); err != nil {
		return nil, err
	}
	img, _, err := image.Decode(file)
	if err != nil {
		return nil, err
	}
	var encoded bytes.Buffer
	err = kitty.EncodeGraphics(&encoded, img, &kitty.Options{
		ID: id, Action: kitty.TransmitAndPut, Format: kitty.PNG, Transmission: kitty.Direct,
		Quite: 2, Chunk: true, VirtualPlacement: true, Columns: imageColumns, Rows: imageRows,
	})
	if err != nil {
		return nil, err
	}
	return &sessionImage{id: id, transmit: encoded.String()}, nil
}

func (picture *sessionImage) view() string {
	var out strings.Builder
	// Unicode placeholders move and clip with Bubble Tea's ordinary text layout.
	fmt.Fprintf(&out, "\x1b[38;2;%d;%d;%dm", picture.id>>16&255, picture.id>>8&255, picture.id&255)
	for row := 0; row < imageRows; row++ {
		if row > 0 {
			out.WriteByte('\n')
		}
		for column := 0; column < imageColumns; column++ {
			out.WriteRune(kitty.Placeholder)
			out.WriteRune(kitty.Diacritic(row))
			out.WriteRune(kitty.Diacritic(column))
		}
	}
	out.WriteString("\x1b[39m")
	return out.String()
}

// Bubble Tea owns the output stream. Upload when it enters its alternate screen,
// keeping binary graphics out of View() and the renderer's text diffing.
type imageOutput struct {
	io.ReadWriteCloser
	images map[string]*sessionImage
}

// Preserve terminal detection and resize events through the graphics writer.
func (out *imageOutput) Fd() uintptr {
	if terminal, ok := out.ReadWriteCloser.(interface{ Fd() uintptr }); ok {
		return terminal.Fd()
	}
	return ^uintptr(0)
}

func (out *imageOutput) clear() error {
	for _, picture := range out.images {
		if _, err := io.WriteString(out.ReadWriteCloser, ansi.KittyGraphics(nil, "a=d", "d=I", fmt.Sprintf("i=%d", picture.id), "q=2")); err != nil {
			return err
		}
	}
	return nil
}

func (out *imageOutput) Write(data []byte) (int, error) {
	if bytes.Contains(data, []byte("\x1b[?1049l")) {
		if err := out.clear(); err != nil {
			return 0, err
		}
	}
	n, err := out.ReadWriteCloser.Write(data)
	if err != nil {
		return n, err
	}
	if bytes.Contains(data, []byte("\x1b[?1049h")) {
		for _, picture := range out.images {
			if _, err := io.WriteString(out.ReadWriteCloser, picture.transmit); err != nil {
				return n, err
			}
		}
	}
	return n, nil
}
