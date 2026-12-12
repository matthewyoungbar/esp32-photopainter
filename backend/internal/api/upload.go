package api

import (
	"errors"
	"io"
	"log"
	"net/http"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/epd"
)

// Upload accepts a multipart/form-data request with the image in the "image" field,
// converts it to an 800x480 4bpp frame for the panel and stores it as image.bin.
func (h *Images) Upload(w http.ResponseWriter, r *http.Request) {
	// Allow a little headroom over the file limit for multipart boundaries and headers.
	r.Body = http.MaxBytesReader(w, r.Body, h.MaxBytes+(1<<20))

	if err := r.ParseMultipartForm(h.MaxBytes); err != nil {
		var mbe *http.MaxBytesError
		if errors.As(err, &mbe) {
			writeError(w, http.StatusRequestEntityTooLarge, "image too large")
			return
		}
		writeError(w, http.StatusBadRequest, "expected multipart/form-data with an \"image\" field")
		return
	}
	defer r.MultipartForm.RemoveAll()

	file, header, err := r.FormFile("image")
	if err != nil {
		writeError(w, http.StatusBadRequest, "missing \"image\" field")
		return
	}
	defer file.Close()

	if header.Size > h.MaxBytes {
		writeError(w, http.StatusRequestEntityTooLarge, "image too large")
		return
	}

	data, err := io.ReadAll(file)
	if err != nil {
		writeError(w, http.StatusBadRequest, "failed to read image")
		return
	}

	// Trust the bytes, not the client-supplied Content-Type.
	contentType := http.DetectContentType(data)
	if !epd.Supported(contentType) {
		writeError(w, http.StatusUnsupportedMediaType, "unsupported image type: "+contentType)
		return
	}

	img, err := epd.Decode(data, contentType)
	if err != nil {
		writeError(w, http.StatusUnprocessableEntity, "could not decode image")
		return
	}

	frame := h.Processor.Process(img)
	if err := h.Uploader.Upload(r.Context(), imageKey, frame); err != nil {
		log.Printf("upload %s: %v", imageKey, err)
		writeError(w, http.StatusBadGateway, "failed to store image")
		return
	}

	writeJSON(w, http.StatusCreated, map[string]any{"key": imageKey, "size": len(frame)})
}
