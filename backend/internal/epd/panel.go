// Package epd converts photos into frame buffers for Waveshare 7.3" e-paper
// panels (800x480, 4 bits per pixel).
package epd

import "fmt"

// Native panel geometry.
const (
	Width  = 800
	Height = 480
	// FrameSize is the length of a frame buffer: 4 bits per pixel, two pixels per byte.
	FrameSize = Width * Height / 2
)

// paletteEntry is one ink the panel can show: the RGB used when dithering and
// the 4-bit code the panel controller expects for it.
type paletteEntry struct {
	rgb  [3]float64
	code byte
}

// Panel describes an e-paper panel's palette.
type Panel struct {
	Name    string
	palette []paletteEntry
}

// Spectra6 is the Spectra 6 panel in the ESP32-S3 PhotoPainter. Codes match
// Waveshare's EPD_7in3e driver.
var Spectra6 = Panel{
	Name: "spectra6",
	palette: []paletteEntry{
		{[3]float64{0, 0, 0}, 0x0},       // black
		{[3]float64{255, 255, 255}, 0x1}, // white
		{[3]float64{255, 255, 0}, 0x2},   // yellow
		{[3]float64{255, 0, 0}, 0x3},     // red
		{[3]float64{0, 0, 255}, 0x5},     // blue
		{[3]float64{0, 255, 0}, 0x6},     // green
	},
}

// ACeP7 is the 7-colour ACeP panel in the original PhotoPainter. Codes match
// Waveshare's EPD_7in3f driver.
var ACeP7 = Panel{
	Name: "acep7",
	palette: []paletteEntry{
		{[3]float64{0, 0, 0}, 0x0},       // black
		{[3]float64{255, 255, 255}, 0x1}, // white
		{[3]float64{0, 255, 0}, 0x2},     // green
		{[3]float64{0, 0, 255}, 0x3},     // blue
		{[3]float64{255, 0, 0}, 0x4},     // red
		{[3]float64{255, 255, 0}, 0x5},   // yellow
		{[3]float64{255, 128, 0}, 0x6},   // orange
	},
}

// PanelByName looks up a panel by its Name; the empty string selects Spectra6.
func PanelByName(name string) (Panel, error) {
	switch name {
	case "", Spectra6.Name:
		return Spectra6, nil
	case ACeP7.Name:
		return ACeP7, nil
	}
	return Panel{}, fmt.Errorf("unknown panel %q (want spectra6 or acep7)", name)
}
