package main

import (
	"image"
	"image/color"
	"testing"
)

func solid(w, h int, c color.Color) image.Image {
	img := image.NewRGBA(image.Rect(0, 0, w, h))
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			img.Set(x, y, c)
		}
	}
	return img
}

// Solid primaries must map every pixel to that ink's panel code.
func TestProcessSolidColours(t *testing.T) {
	cases := []struct {
		panel Panel
		c     color.RGBA
		code  byte
	}{
		{panelSpectra6, color.RGBA{0, 0, 0, 255}, 0x0},
		{panelSpectra6, color.RGBA{255, 255, 255, 255}, 0x1},
		{panelSpectra6, color.RGBA{255, 255, 0, 255}, 0x2},
		{panelSpectra6, color.RGBA{255, 0, 0, 255}, 0x3},
		{panelSpectra6, color.RGBA{0, 0, 255, 255}, 0x5},
		{panelSpectra6, color.RGBA{0, 255, 0, 255}, 0x6},
		{panelACeP7, color.RGBA{255, 0, 0, 255}, 0x4},
		{panelACeP7, color.RGBA{0, 255, 0, 255}, 0x2},
	}
	for _, tc := range cases {
		frame := Processor{Panel: tc.panel}.Process(solid(64, 48, tc.c))
		if len(frame) != frameSize {
			t.Fatalf("frame is %d bytes, want %d", len(frame), frameSize)
		}
		want := tc.code<<4 | tc.code
		for i, b := range frame {
			if b != want {
				t.Fatalf("%s %v: byte %d = %#x, want %#x", tc.panel.Name, tc.c, i, b, want)
			}
		}
	}
}

// A gradient exercises dithering; every nibble must be a valid code for the panel.
func TestProcessCodesValid(t *testing.T) {
	src := image.NewRGBA(image.Rect(0, 0, 300, 200))
	for y := 0; y < 200; y++ {
		for x := 0; x < 300; x++ {
			src.Set(x, y, color.RGBA{uint8(x * 255 / 299), uint8(y * 255 / 199), 128, 255})
		}
	}
	for _, panel := range []Panel{panelSpectra6, panelACeP7} {
		valid := map[byte]bool{}
		for _, e := range panel.palette {
			valid[e.code] = true
		}
		for _, portrait := range []bool{false, true} {
			frame := Processor{Panel: panel, Portrait: portrait}.Process(src)
			for i, b := range frame {
				if !valid[b>>4] || !valid[b&0xF] {
					t.Fatalf("%s portrait=%t: byte %d = %#x has invalid code", panel.Name, portrait, i, b)
				}
			}
		}
	}
}

// In portrait, the image's top edge must land on the panel's right edge.
func TestProcessPortraitRotation(t *testing.T) {
	// 480x800 image: top half white, bottom half black.
	src := image.NewRGBA(image.Rect(0, 0, 480, 800))
	for y := 0; y < 800; y++ {
		c := color.RGBA{0, 0, 0, 255}
		if y < 400 {
			c = color.RGBA{255, 255, 255, 255}
		}
		for x := 0; x < 480; x++ {
			src.Set(x, y, c)
		}
	}
	frame := Processor{Panel: panelSpectra6, Portrait: true}.Process(src)
	// Row 240, far left (bottom of image) should be black; far right (top) white.
	row := frame[240*displayWidth/2 : 241*displayWidth/2]
	if row[0] != 0x00 {
		t.Errorf("left edge = %#x, want black 0x00", row[0])
	}
	if row[len(row)-1] != 0x11 {
		t.Errorf("right edge = %#x, want white 0x11", row[len(row)-1])
	}
}

// Fully transparent pixels must render as white paper, not black.
func TestProcessTransparentIsWhite(t *testing.T) {
	frame := Processor{Panel: panelSpectra6}.Process(solid(64, 48, color.NRGBA{0, 0, 0, 0}))
	for i, b := range frame {
		if b != 0x11 {
			t.Fatalf("byte %d = %#x, want white 0x11", i, b)
		}
	}
}

// Limited-range white/black (Y=235/16) must expand to full-range 255/0.
func TestLimitedRangeToRGB(t *testing.T) {
	yc := image.NewYCbCr(image.Rect(0, 0, 2, 1), image.YCbCrSubsampleRatio444)
	yc.Y[0], yc.Y[1] = 235, 16
	for i := range yc.Cb {
		yc.Cb[i], yc.Cr[i] = 128, 128
	}
	out := limitedRangeToRGB(yc).(*image.NRGBA)
	if c := out.NRGBAAt(0, 0); c != (color.NRGBA{255, 255, 255, 255}) {
		t.Errorf("white = %v", c)
	}
	if c := out.NRGBAAt(1, 0); c != (color.NRGBA{0, 0, 0, 255}) {
		t.Errorf("black = %v", c)
	}
}
