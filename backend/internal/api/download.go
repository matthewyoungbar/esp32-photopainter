package api

import (
	"errors"
	"io"
	"log"
	"net/http"
	"strconv"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/storage"
)

// Download streams the current panel frame (image.bin) to the device.
//
// It honours If-None-Match: a device that sends back the ETag from its last
// fetch gets 304 Not Modified when the image hasn't changed, so it can skip
// both the download and the (slow, power-hungry) panel refresh.
func (h *Images) Download(w http.ResponseWriter, r *http.Request) {
	obj, err := h.Fetcher.Fetch(r.Context(), imageKey, r.Header.Get("If-None-Match"))
	switch {
	case errors.Is(err, storage.ErrNotModified):
		w.WriteHeader(http.StatusNotModified)
		return
	case errors.Is(err, storage.ErrNotFound):
		writeError(w, http.StatusNotFound, "no image uploaded yet")
		return
	case err != nil:
		log.Printf("fetch %s: %v", imageKey, err)
		writeError(w, http.StatusBadGateway, "failed to fetch image")
		return
	}
	defer obj.Body.Close()

	w.Header().Set("Content-Type", "application/octet-stream")
	w.Header().Set("Content-Length", strconv.FormatInt(obj.Size, 10))
	w.Header().Set("Cache-Control", "no-cache")
	if obj.ETag != "" {
		w.Header().Set("ETag", obj.ETag)
	}
	w.WriteHeader(http.StatusOK)

	// Headers are already sent, so a failure here can only be logged.
	if _, err := io.Copy(w, obj.Body); err != nil {
		log.Printf("stream %s: %v", imageKey, err)
	}
}
