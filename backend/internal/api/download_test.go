package api

import (
	"bytes"
	"context"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"testing"

	"github.com/matthewyoungbar/esp32-photopainter/backend/internal/storage"
)

type fakeFetcher struct {
	objects map[string][]byte
	etag    string
	err     error
}

func (f *fakeFetcher) Fetch(_ context.Context, key, ifNoneMatch string) (*storage.Object, error) {
	if f.err != nil {
		return nil, f.err
	}
	data, ok := f.objects[key]
	if !ok {
		return nil, storage.ErrNotFound
	}
	if ifNoneMatch != "" && ifNoneMatch == f.etag {
		return nil, storage.ErrNotModified
	}
	return &storage.Object{
		Body: io.NopCloser(bytes.NewReader(data)),
		Size: int64(len(data)),
		ETag: f.etag,
	}, nil
}

// testToken is the device token the tests' router is configured with.
const testToken = "test-token-0123456789abcdef"

var testConfig = RouterConfig{DeviceToken: testToken}

func TestDownload(t *testing.T) {
	frame := bytes.Repeat([]byte{0x11}, 64)
	const etag = `"abc123"`

	tests := []struct {
		name        string
		fetcher     *fakeFetcher
		ifNoneMatch string
		wantStatus  int
		wantBody    []byte
	}{
		{
			name:       "ok",
			fetcher:    &fakeFetcher{objects: map[string][]byte{imageKey: frame}, etag: etag},
			wantStatus: http.StatusOK,
			wantBody:   frame,
		},
		{
			name:        "stale etag",
			fetcher:     &fakeFetcher{objects: map[string][]byte{imageKey: frame}, etag: etag},
			ifNoneMatch: `"old"`,
			wantStatus:  http.StatusOK,
			wantBody:    frame,
		},
		{
			name:        "not modified",
			fetcher:     &fakeFetcher{objects: map[string][]byte{imageKey: frame}, etag: etag},
			ifNoneMatch: etag,
			wantStatus:  http.StatusNotModified,
		},
		{
			name:       "nothing uploaded",
			fetcher:    &fakeFetcher{objects: map[string][]byte{}},
			wantStatus: http.StatusNotFound,
		},
		{
			name:       "store error",
			fetcher:    &fakeFetcher{err: errors.New("boom")},
			wantStatus: http.StatusBadGateway,
		},
	}

	for _, tc := range tests {
		t.Run(tc.name, func(t *testing.T) {
			h := &Images{Fetcher: tc.fetcher}
			req := httptest.NewRequest(http.MethodGet, "/api/device/image", nil)
			req.Header.Set("Authorization", "Bearer "+testToken)
			if tc.ifNoneMatch != "" {
				req.Header.Set("If-None-Match", tc.ifNoneMatch)
			}
			rec := httptest.NewRecorder()
			NewRouter(h, testConfig).ServeHTTP(rec, req)

			if rec.Code != tc.wantStatus {
				t.Fatalf("status = %d, want %d; body=%s", rec.Code, tc.wantStatus, rec.Body)
			}
			if tc.wantStatus != http.StatusOK {
				return
			}
			if !bytes.Equal(rec.Body.Bytes(), tc.wantBody) {
				t.Errorf("body = %x, want %x", rec.Body.Bytes(), tc.wantBody)
			}
			if got := rec.Header().Get("ETag"); got != etag {
				t.Errorf("ETag = %q, want %q", got, etag)
			}
			if got := rec.Header().Get("Content-Type"); got != "application/octet-stream" {
				t.Errorf("Content-Type = %q", got)
			}
		})
	}
}

func TestDownloadRequiresToken(t *testing.T) {
	h := &Images{Fetcher: &fakeFetcher{objects: map[string][]byte{imageKey: {0x11}}}}
	req := httptest.NewRequest(http.MethodGet, "/api/device/image", nil)
	rec := httptest.NewRecorder()
	NewRouter(h, testConfig).ServeHTTP(rec, req)

	if rec.Code != http.StatusUnauthorized {
		t.Fatalf("status = %d, want %d", rec.Code, http.StatusUnauthorized)
	}
}
