package epd

import (
	"bytes"
	"image"
	"image/color"
	_ "image/gif"
	_ "image/jpeg"

	"github.com/disintegration/imaging"
	_ "golang.org/x/image/bmp"
	_ "golang.org/x/image/webp"
)

var supportedTypes = map[string]bool{
	"image/jpeg": true,
	"image/png":  true,
	"image/gif":  true,
	"image/webp": true,
	"image/bmp":  true,
}

// Supported reports whether Decode can read images of the given MIME type.
func Supported(contentType string) bool {
	return supportedTypes[contentType]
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
