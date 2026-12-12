package api

import (
	"net/http"

	"github.com/go-chi/chi/v5"
	"github.com/go-chi/chi/v5/middleware"
	"github.com/go-chi/cors"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/auth"
)

// RouterConfig holds the settings NewRouter needs besides the handlers.
type RouterConfig struct {
	// CORSOrigins are the browser origins allowed to call the API. Empty allows
	// any origin, so callers should always set it outside tests.
	CORSOrigins []string
	// DeviceToken is the bearer token the ESP32 must present.
	DeviceToken string
}

// NewRouter wires the API's routes and middleware.
func NewRouter(images *Images, cfg RouterConfig) http.Handler {
	r := chi.NewRouter()
	r.Use(middleware.RequestID)
	r.Use(middleware.Logger)
	r.Use(middleware.Recoverer)
	r.Use(cors.Handler(cors.Options{
		AllowedOrigins: cfg.CORSOrigins,
		AllowedMethods: []string{http.MethodGet, http.MethodPost, http.MethodOptions},
		AllowedHeaders: []string{"Content-Type"},
		MaxAge:         300,
	}))

	r.Get("/health", func(w http.ResponseWriter, _ *http.Request) {
		w.Write([]byte("ok"))
	})
	r.Route("/api", func(r chi.Router) {
		r.Post("/images", images.Upload)

		// Endpoints called by the ESP32.
		r.Route("/device", func(r chi.Router) {
			r.Use(auth.RequireToken(cfg.DeviceToken))
			r.Get("/image", images.Download)
		})
	})
	return r
}
