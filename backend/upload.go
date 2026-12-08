package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"io"
	"log"
	"net/http"

	"github.com/aws/aws-sdk-go-v2/aws"
	"github.com/aws/aws-sdk-go-v2/service/s3"
)

// imageKey is the single object the device fetches; each upload replaces it.
const imageKey = "image.bin"

var allowedTypes = map[string]bool{
	"image/jpeg": true,
	"image/png":  true,
	"image/gif":  true,
	"image/webp": true,
	"image/bmp":  true,
}

// Uploader stores an object. Abstracted so the handler can be tested without S3.
type Uploader interface {
	Upload(ctx context.Context, key string, body []byte) error
}

type s3Uploader struct {
	client *s3.Client
	bucket string
}

func (u *s3Uploader) Upload(ctx context.Context, key string, body []byte) error {
	_, err := u.client.PutObject(ctx, &s3.PutObjectInput{
		Bucket:        aws.String(u.bucket),
		Key:           aws.String(key),
		Body:          bytes.NewReader(body),
		ContentType:   aws.String("application/octet-stream"),
		ContentLength: aws.Int64(int64(len(body))),
	})
	return err
}

type imageHandler struct {
	uploader  Uploader
	processor Processor
	maxBytes  int64
}

// upload accepts a multipart/form-data request with the image in the "image" field,
// converts it to an 800x480 4bpp frame for the panel and stores it as image.bin.
func (h *imageHandler) upload(w http.ResponseWriter, r *http.Request) {
	// Allow a little headroom over the file limit for multipart boundaries and headers.
	r.Body = http.MaxBytesReader(w, r.Body, h.maxBytes+(1<<20))

	if err := r.ParseMultipartForm(h.maxBytes); err != nil {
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

	if header.Size > h.maxBytes {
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
	if !allowedTypes[contentType] {
		writeError(w, http.StatusUnsupportedMediaType, "unsupported image type: "+contentType)
		return
	}

	img, err := Decode(data, contentType)
	if err != nil {
		writeError(w, http.StatusUnprocessableEntity, "could not decode image")
		return
	}

	frame := h.processor.Process(img)
	if err := h.uploader.Upload(r.Context(), imageKey, frame); err != nil {
		log.Printf("upload %s: %v", imageKey, err)
		writeError(w, http.StatusBadGateway, "failed to store image")
		return
	}

	writeJSON(w, http.StatusCreated, map[string]any{"key": imageKey, "size": len(frame)})
}

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	json.NewEncoder(w).Encode(v)
}

func writeError(w http.ResponseWriter, status int, msg string) {
	writeJSON(w, status, map[string]string{"error": msg})
}
