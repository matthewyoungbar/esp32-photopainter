package epd

import (
	"image"
	"image/color"

	"github.com/disintegration/imaging"
)

// Processor turns an arbitrary photo into a frame for the panel.
type Processor struct {
	Panel    Panel
	Portrait bool // frame is mounted portrait: fill 480x800 and rotate into the buffer
}

// Process returns a FrameSize-byte buffer: row-major, high nibble = left pixel.
func (p Processor) Process(src image.Image) []byte {
	w, h := Width, Height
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
	frame := make([]byte, FrameSize)
	for y := 0; y < Height; y++ {
		for x := 0; x < Width; x++ {
			sx, sy := x, y
			if p.Portrait {
				// Panel pixel (x, y) shows image pixel (y, h-1-x).
				sx, sy = y, h-1-x
			}
			code := p.Panel.palette[idx[sy*w+sx]].code
			i := y*Width + x
			if i%2 == 0 {
				frame[i/2] = code << 4
			} else {
				frame[i/2] |= code
			}
		}
	}
	return frame
}
