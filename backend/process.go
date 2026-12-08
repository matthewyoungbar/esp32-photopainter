package main

import (
	"bytes"
	"fmt"
	"image"
	"image/color"
	_ "image/gif"
	_ "image/jpeg"

	"github.com/disintegration/imaging"
	_ "golang.org/x/image/bmp"
	_ "golang.org/x/image/webp"
)

const (
	displayWidth  = 800
	displayHeight = 480
	// 4 bits per pixel, two pixels per byte.
	frameSize = displayWidth * displayHeight / 2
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

// Codes match Waveshare's EPD_7in3e driver (Spectra 6, ESP32-S3 PhotoPainter).
var panelSpectra6 = Panel{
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

// Codes match Waveshare's EPD_7in3f driver (7-colour ACeP, original PhotoPainter).
var panelACeP7 = Panel{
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

func panelByName(name string) (Panel, error) {
	switch name {
	case "", panelSpectra6.Name:
		return panelSpectra6, nil
	case panelACeP7.Name:
		return panelACeP7, nil
	}
	return Panel{}, fmt.Errorf("unknown panel %q (want spectra6 or acep7)", name)
}

// Processor turns an arbitrary photo into a frame for the panel.
type Processor struct {
	Panel    Panel
	Portrait bool // frame is mounted portrait: fill 480x800 and rotate into the buffer
}

// Decode reads any supported image format, applying JPEG EXIF orientation.
// contentType is the sniffed MIME type of data.
func Decode(data []byte, contentType string) (image.Image, error) {
	img, err := imaging.Decode(bytes.NewReader(data), imaging.AutoOrientation(true))
	if err != nil {
		return nil, err
	}
	if contentType == "image/webp" {
		img = limitedRangeToRGB(img)
	}
	return img, nil
}

// limitedRangeToRGB converts lossy-WebP output to RGB. VP8 stores BT.601
// limited-range YCbCr (Y 16–235), but x/image/webp returns it as image.YCbCr,
// which Go converts as full range: whites decode as 235 grey and blacks as 16.
// Lossless WebP decodes to NRGBA and is returned unchanged.
func limitedRangeToRGB(img image.Image) image.Image {
	var (
		yc    *image.YCbCr
		alpha func(x, y int) uint8
	)
	switch m := img.(type) {
	case *image.YCbCr:
		yc = m
		alpha = func(int, int) uint8 { return 255 }
	case *image.NYCbCrA:
		yc = &m.YCbCr
		alpha = func(x, y int) uint8 { return m.A[m.AOffset(x, y)] }
	default:
		return img
	}

	clamp := func(v float64) uint8 { return uint8(min(max(v+0.5, 0), 255)) }
	b := yc.Bounds()
	out := image.NewNRGBA(b)
	for y := b.Min.Y; y < b.Max.Y; y++ {
		for x := b.Min.X; x < b.Max.X; x++ {
			Y := 1.164 * (float64(yc.Y[yc.YOffset(x, y)]) - 16)
			ci := yc.COffset(x, y)
			cb, cr := float64(yc.Cb[ci])-128, float64(yc.Cr[ci])-128
			out.SetNRGBA(x, y, color.NRGBA{
				R: clamp(Y + 1.596*cr),
				G: clamp(Y - 0.392*cb - 0.813*cr),
				B: clamp(Y + 2.017*cb),
				A: alpha(x, y),
			})
		}
	}
	return out
}

// Process returns a frameSize-byte buffer: row-major, high nibble = left pixel.
func (p Processor) Process(src image.Image) []byte {
	w, h := displayWidth, displayHeight
	if p.Portrait {
		w, h = h, w
	}

	// Flatten transparency onto white (the panel's paper colour), crop to fill
	// the frame, then punch up colour: e-paper inks are muted.
	sb := src.Bounds()
	flat := imaging.Overlay(imaging.New(sb.Dx(), sb.Dy(), color.White), src, image.Point{}, 1)
	img := imaging.Fill(flat, w, h, imaging.Center, imaging.Lanczos)
	img = imaging.AdjustSaturation(img, 30)
	img = imaging.AdjustContrast(img, 10)

	return p.pack(p.dither(img), w, h)
}

// dither applies Floyd–Steinberg error diffusion to the panel palette and
// returns the palette index of every pixel.
func (p Processor) dither(img *image.NRGBA) []int {
	b := img.Bounds()
	w, h := b.Dx(), b.Dy()

	// Working buffer in float so diffused error isn't clipped early.
	px := make([][3]float64, w*h)
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			c := img.NRGBAAt(b.Min.X+x, b.Min.Y+y)
			px[y*w+x] = [3]float64{float64(c.R), float64(c.G), float64(c.B)}
		}
	}

	idx := make([]int, w*h)
	spread := func(x, y int, e [3]float64, f float64) {
		if x < 0 || x >= w || y >= h {
			return
		}
		q := &px[y*w+x]
		for i := range q {
			q[i] += e[i] * f
		}
	}

	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			// Clamp so accumulated error can't push a pixel far out of gamut,
			// which otherwise shows up as speckle in flat whites and blacks.
			old := px[y*w+x]
			for i := range old {
				old[i] = min(max(old[i], 0), 255)
			}
			k := p.nearest(old)
			idx[y*w+x] = k
			c := p.Panel.palette[k].rgb

			e := [3]float64{old[0] - c[0], old[1] - c[1], old[2] - c[2]}
			spread(x+1, y, e, 7.0/16)
			spread(x-1, y+1, e, 3.0/16)
			spread(x, y+1, e, 5.0/16)
			spread(x+1, y+1, e, 1.0/16)
		}
	}
	return idx
}

// nearest returns the index of the palette colour closest to c, using a
// perceptually weighted RGB distance.
func (p Processor) nearest(c [3]float64) int {
	best, bestD := 0, -1.0
	for i, e := range p.Panel.palette {
		dr, dg, db := c[0]-e.rgb[0], c[1]-e.rgb[1], c[2]-e.rgb[2]
		d := 0.30*dr*dr + 0.59*dg*dg + 0.11*db*db
		if bestD < 0 || d < bestD {
			best, bestD = i, d
		}
	}
	return best
}

// pack converts palette indices (w x h, viewing orientation) into the panel's
// native 800x480 4bpp buffer. For portrait, the image is rotated 90° clockwise
// so its top edge lands on the panel's right edge.
func (p Processor) pack(idx []int, w, h int) []byte {
	frame := make([]byte, frameSize)
	for y := 0; y < displayHeight; y++ {
		for x := 0; x < displayWidth; x++ {
			sx, sy := x, y
			if p.Portrait {
				// Panel pixel (x, y) shows image pixel (y, h-1-x).
				sx, sy = y, h-1-x
			}
			code := p.Panel.palette[idx[sy*w+sx]].code
			i := y*displayWidth + x
			if i%2 == 0 {
				frame[i/2] = code << 4
			} else {
				frame[i/2] |= code
			}
		}
	}
	return frame
}
