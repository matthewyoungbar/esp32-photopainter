// Package storage abstracts the object store that holds the current frame.
package storage

import (
	"context"
	"errors"
	"io"
)

var (
	// ErrNotFound means the requested object does not exist.
	ErrNotFound = errors.New("object not found")
	// ErrNotModified means the object's ETag matches the one the caller already has.
	ErrNotModified = errors.New("object not modified")
)

// Uploader stores an object.
type Uploader interface {
	Upload(ctx context.Context, key string, body []byte) error
}

// Fetcher retrieves an object. If ifNoneMatch is non-empty and equals the
// object's current ETag, it returns ErrNotModified instead of the body.
type Fetcher interface {
	Fetch(ctx context.Context, key, ifNoneMatch string) (*Object, error)
}

// Object is a fetched object. The caller must close Body.
type Object struct {
	Body io.ReadCloser
	Size int64
	ETag string
}
