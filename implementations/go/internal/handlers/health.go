package handlers

import (
	"context"
	"encoding/json"
	"net/http"
	"strconv"
	"time"

	"github.com/learn-meta/radio-go/ent"
)

// HealthResponse represents the health check response
type HealthResponse struct {
	Status         string            `json:"status"`
	Timestamp      int64             `json:"timestamp"`
	Version        string            `json:"version"`
	DatabaseStatus string            `json:"databaseStatus"`
	Details        map[string]string `json:"details,omitempty"`
}

// HealthHandler handles health check requests
type HealthHandler struct {
	client *ent.Client
}

// NewHealthHandler creates a new health handler
func NewHealthHandler(client *ent.Client) *HealthHandler {
	return &HealthHandler{
		client: client,
	}
}

// ServeHTTP handles health check requests
func (h *HealthHandler) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	ctx, cancel := context.WithTimeout(r.Context(), 2*time.Second)
	defer cancel()

	response := HealthResponse{
		Status:    "healthy",
		Timestamp: time.Now().Unix(),
		Version:   "1.0.0",
		Details:   make(map[string]string),
	}

	// Check database connection
	if h.client != nil {
		// Try a simple query to check database connectivity
		count, err := h.client.RadioCall.Query().Count(ctx)
		if err != nil {
			response.Status = "degraded"
			response.DatabaseStatus = "error"
			response.Details["database_error"] = err.Error()
		} else {
			response.DatabaseStatus = "connected"
			response.Details["total_calls"] = strconv.Itoa(count)
		}
	} else {
		response.DatabaseStatus = "not_configured"
	}

	// Set appropriate HTTP status
	status := http.StatusOK
	if response.Status == "unhealthy" {
		status = http.StatusServiceUnavailable
	} else if response.Status == "degraded" {
		status = http.StatusPartialContent
	}

	// Return JSON response
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	json.NewEncoder(w).Encode(response)
}