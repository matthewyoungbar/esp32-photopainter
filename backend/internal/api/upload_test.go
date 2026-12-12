package api

import (
	"bytes"
	"context"
	"image"
	"image/color"
	"image/png"
	"mime/multipart"
	"net/http"
	"net/http/httptest"
	"testing"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/epd"
)

type fakeUploader struct {
	objects map[string][]byte
}

func (f *fakeUploader) Upload(_ context.Context, key string, body []byte) error {
	f.objects[key] = body
	return nil
}

func multipartBody(t *testing.T, field string, data []byte) (*bytes.Buffer, string) {
	t.Helper()
	var buf bytes.Buffer
	mw := multipart.NewWriter(&buf)
	fw, err := mw.CreateFormFile(field, "photo")
	if err != nil {
		t.Fatal(err)
	}
	fw.Write(data)
	mw.Close()
	return &buf, mw.FormDataContentType()
}

func solidPNG(t *testing.T, w, h int, c color.Color) []byte {
	t.Helper()
	img := image.NewRGBA(image.Rect(0, 0, w, h))
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			img.Set(x, y, c)
		}
	}
	var buf bytes.Buffer
	if err := png.Encode(&buf, img); err != nil {
		t.Fatal(err)
	}
	return buf.Bytes()
}

func TestUpload(t *testing.T) {
	img := solidPNG(t, 40, 30, color.RGBA{255, 0, 0, 255})

	tests := []struct {
		name       string
		field      string
		data       []byte
		maxBytes   int64
		wantStatus int
	}{
		{"png ok", "image", img, 1 << 20, http.StatusCreated},
		{"not an image", "image", []byte("hello world"), 1 << 20, http.StatusUnsupportedMediaType},
		{"truncated image", "image", img[:60], 1 << 20, http.StatusUnprocessableEntity},
		{"wrong field", "file", img, 1 << 20, http.StatusBadRequest},
		{"too large", "image", img, 10, http.StatusRequestEntityTooLarge},
	}

	for _, tc := range tests {
		t.Run(tc.name, func(t *testing.T) {
			up := &fakeUploader{objects: map[string][]byte{}}
			h := &Images{
				Uploader:  up,
				Processor: epd.Processor{Panel: epd.Spectra6},
				MaxBytes:  tc.maxBytes,
			}
			body, ct := multipartBody(t, tc.field, tc.data)

			req := httptest.NewRequest(http.MethodPost, "/api/images", body)
			req.Header.Set("Content-Type", ct)
			rec := httptest.NewRecorder()
			NewRouter(h, testConfig).ServeHTTP(rec, req)

			if rec.Code != tc.wantStatus {
				t.Fatalf("status = %d, want %d; body=%s", rec.Code, tc.wantStatus, rec.Body)
			}
			if tc.wantStatus != http.StatusCreated {
				if len(up.objects) != 0 {
					t.Errorf("stored %d objects on failure", len(up.objects))
				}
				return
			}

			if len(up.objects) != 1 {
				t.Fatalf("stored %d objects, want 1", len(up.objects))
			}
			frame, ok := up.objects["image.bin"]
			if !ok {
				t.Fatal("image.bin not stored")
			}
			if len(frame) != epd.FrameSize {
				t.Errorf("frame is %d bytes, want %d", len(frame), epd.FrameSize)
			}
			// Solid red must come out as Spectra 6 red (0x3) in every pixel.
			for i, b := range frame {
				if b != 0x33 {
					t.Fatalf("byte %d = %#x, want 0x33", i, b)
				}
			}
		})
	}
}
