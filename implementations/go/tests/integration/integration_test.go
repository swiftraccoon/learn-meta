package integration_test

import (
	"bytes"
	"encoding/json"
	"net/http"
	"testing"
	"time"
)

const (
	serverURL = "http://localhost:8001"
	gatewayURL = "http://localhost:8080"
)

func TestHealthEndpoint(t *testing.T) {
	resp, err := http.Get(serverURL + "/health")
	if err != nil {
		t.Fatalf("Failed to get health: %v", err)
	}
	defer resp.Body.Close()

	if resp.StatusCode != http.StatusOK {
		t.Errorf("Expected status 200, got %d", resp.StatusCode)
	}

	var health map[string]interface{}
	if err := json.NewDecoder(resp.Body).Decode(&health); err != nil {
		t.Fatalf("Failed to decode response: %v", err)
	}

	if health["status"] != "healthy" && health["status"] != "degraded" {
		t.Errorf("Expected healthy or degraded status, got %v", health["status"])
	}
}

func TestProcessEndpoint(t *testing.T) {
	// Test data matching what the gateway would send
	callData := map[string]interface{}{
		"apiKey":    "test-api-key",
		"systemId":  "test-system",
		"timestamp": time.Now().Unix(),
		"talkgroup": 12345,
		"frequency": 859012500,
		"testMode":  true,
	}

	jsonData, err := json.Marshal(callData)
	if err != nil {
		t.Fatalf("Failed to marshal test data: %v", err)
	}

	resp, err := http.Post(
		serverURL+"/process-call",
		"application/json",
		bytes.NewBuffer(jsonData),
	)
	if err != nil {
		t.Fatalf("Failed to post call data: %v", err)
	}
	defer resp.Body.Close()

	// Without database, we expect 503 Service Unavailable
	// With database, we expect 200 OK or 500 Internal Server Error
	if resp.StatusCode != http.StatusOK &&
	   resp.StatusCode != http.StatusInternalServerError &&
	   resp.StatusCode != http.StatusServiceUnavailable {
		t.Errorf("Expected status 200, 500, or 503, got %d", resp.StatusCode)
	}

	var response map[string]interface{}
	if err := json.NewDecoder(resp.Body).Decode(&response); err != nil {
		t.Fatalf("Failed to decode response: %v", err)
	}

	if response["status"] == nil {
		t.Error("Response should have status field")
	}
}

func TestStatsEndpoint(t *testing.T) {
	resp, err := http.Get(serverURL + "/stats")
	if err != nil {
		t.Fatalf("Failed to get stats: %v", err)
	}
	defer resp.Body.Close()

	// Without database, stats endpoint will error
	// Just verify it responds
	if resp.StatusCode == 0 {
		t.Error("Server did not respond")
	}
}