// Package api implements the HTTP API used by the web UI and the ESP32.
package api

import (
	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/epd"
	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/storage"
)

// imageKey is the single object the device fetches; each upload replaces it.
const imageKey = "image.bin"

// Images serves uploads from the UI and downloads by the device.
type Images struct {
	Uploader  storage.Uploader
	Fetcher   storage.Fetcher
	Processor epd.Processor
	MaxBytes  int64 // largest accepted upload
}
