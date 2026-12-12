package main

import (
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/auth"
	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/epd"
)

// config is the server's settings, read from the environment.
type config struct {
	Addr        string
	Bucket      string
	S3Endpoint  string // optional: S3-compatible store (MinIO, R2, LocalStack)
	MaxBytes    int64
	Panel       epd.Panel
	Portrait    bool
	CORSOrigins []string
	DeviceToken string
}

// loadConfig reads and validates the environment.
func loadConfig() (config, error) {
	cfg := config{
		Addr:        envOr("ADDR", ":8080"),
		Bucket:      os.Getenv("S3_BUCKET"),
		S3Endpoint:  os.Getenv("S3_ENDPOINT"),
		MaxBytes:    10 << 20,                          // 10 MiB
		CORSOrigins: []string{"http://localhost:5173"}, // Vite dev server
		// Shared secret the device sends as "Authorization: Bearer <token>".
		// Generate one per deployment, e.g. `openssl rand -hex 32`.
		DeviceToken: os.Getenv("DEVICE_TOKEN"),
	}

	if cfg.Bucket == "" {
		return config{}, errors.New("S3_BUCKET must be set")
	}
	if len(cfg.DeviceToken) < auth.MinTokenLen {
		return config{}, fmt.Errorf("DEVICE_TOKEN must be set to at least %d characters", auth.MinTokenLen)
	}

	if v := os.Getenv("MAX_UPLOAD_BYTES"); v != "" {
		n, err := strconv.ParseInt(v, 10, 64)
		if err != nil || n <= 0 {
			return config{}, fmt.Errorf("invalid MAX_UPLOAD_BYTES %q", v)
		}
		cfg.MaxBytes = n
	}

	panel, err := epd.PanelByName(os.Getenv("PANEL"))
	if err != nil {
		return config{}, err
	}
	cfg.Panel = panel

	switch o := os.Getenv("ORIENTATION"); o {
	case "", "landscape":
	case "portrait":
		cfg.Portrait = true
	default:
		return config{}, fmt.Errorf("invalid ORIENTATION %q (want landscape or portrait)", o)
	}

	if v := os.Getenv("CORS_ORIGINS"); v != "" {
		cfg.CORSOrigins = strings.Split(v, ",")
	}

	return cfg, nil
}

func envOr(key, fallback string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return fallback
}
