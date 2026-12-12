// Command server runs the photopainter backend: it accepts photo uploads from
// the web UI, converts them to e-paper frames, and serves them to the ESP32.
package main

import (
	"context"
	"errors"
	"fmt"
	"log"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"

	"github.com/aws/aws-sdk-go-v2/aws"
	awsconfig "github.com/aws/aws-sdk-go-v2/config"
	"github.com/aws/aws-sdk-go-v2/service/s3"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/api"
	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/epd"
	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/storage"
)

func main() {
	if err := run(); err != nil {
		log.Fatal(err)
	}
}

func run() error {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	cfg, err := loadConfig()
	if err != nil {
		return err
	}

	// Credentials and region come from the standard AWS chain
	// (AWS_ACCESS_KEY_ID / AWS_SECRET_ACCESS_KEY / AWS_REGION, ~/.aws, IAM role, ...).
	awsCfg, err := awsconfig.LoadDefaultConfig(ctx)
	if err != nil {
		return fmt.Errorf("load AWS config: %w", err)
	}
	client := s3.NewFromConfig(awsCfg, func(o *s3.Options) {
		if cfg.S3Endpoint != "" {
			o.BaseEndpoint = aws.String(cfg.S3Endpoint)
			o.UsePathStyle = true
		}
	})
	store := storage.NewS3(client, cfg.Bucket)

	images := &api.Images{
		Uploader:  store,
		Fetcher:   store,
		Processor: epd.Processor{Panel: cfg.Panel, Portrait: cfg.Portrait},
		MaxBytes:  cfg.MaxBytes,
	}
	srv := &http.Server{
		Addr: cfg.Addr,
		Handler: api.NewRouter(images, api.RouterConfig{
			CORSOrigins: cfg.CORSOrigins,
			DeviceToken: cfg.DeviceToken,
		}),
		ReadHeaderTimeout: 10 * time.Second,
	}

	errc := make(chan error, 1)
	go func() {
		log.Printf("listening on %s (bucket=%s panel=%s portrait=%t)", cfg.Addr, cfg.Bucket, cfg.Panel.Name, cfg.Portrait)
		if err := srv.ListenAndServe(); err != nil && !errors.Is(err, http.ErrServerClosed) {
			errc <- fmt.Errorf("server: %w", err)
		}
		close(errc)
	}()

	select {
	case err := <-errc:
		return err
	case <-ctx.Done():
	}

	shutdownCtx, cancel := context.WithTimeout(context.Background(), 15*time.Second)
	defer cancel()
	if err := srv.Shutdown(shutdownCtx); err != nil {
		return fmt.Errorf("shutdown: %w", err)
	}
	return nil
}
