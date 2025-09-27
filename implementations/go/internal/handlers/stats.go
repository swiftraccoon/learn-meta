package handlers

import (
	"context"
	"encoding/json"
	"fmt"
	"net/http"
	"time"

	"github.com/learn-meta/radio-go/ent"
	"github.com/learn-meta/radio-go/ent/radiocall"
)

// StatsResponse represents the statistics response
type StatsResponse struct {
	TotalCalls        int64             `json:"totalCalls"`
	CallsToday        int               `json:"callsToday"`
	CallsThisHour     int               `json:"callsThisHour"`
	CallsPerSystem    map[string]int64  `json:"callsPerSystem"`
	CallsPerTalkgroup map[string]int64  `json:"callsPerTalkgroup"`
	LastUpdated       int64             `json:"lastUpdated"`
}

// StatsHandler handles statistics requests
type StatsHandler struct {
	client *ent.Client
}

// NewStatsHandler creates a new stats handler
func NewStatsHandler(client *ent.Client) *StatsHandler {
	return &StatsHandler{
		client: client,
	}
}

// ServeHTTP handles statistics requests
func (h *StatsHandler) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	// Check if database is available
	if h.client == nil {
		w.WriteHeader(http.StatusServiceUnavailable)
		json.NewEncoder(w).Encode(map[string]string{
			"error": "Database not available",
		})
		return
	}

	ctx, cancel := context.WithTimeout(r.Context(), 5*time.Second)
	defer cancel()

	stats, err := h.getStatistics(ctx)
	if err != nil {
		w.WriteHeader(http.StatusInternalServerError)
		json.NewEncoder(w).Encode(map[string]string{
			"error": err.Error(),
		})
		return
	}

	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(stats)
}

// getStatistics gathers statistics from the database
func (h *StatsHandler) getStatistics(ctx context.Context) (*StatsResponse, error) {
	stats := &StatsResponse{
		CallsPerSystem:    make(map[string]int64),
		CallsPerTalkgroup: make(map[string]int64),
		LastUpdated:       time.Now().Unix(),
	}

	// Get total calls
	totalCalls, err := h.client.RadioCall.Query().Count(ctx)
	if err != nil {
		return nil, err
	}
	stats.TotalCalls = int64(totalCalls)

	// Get calls today
	startOfDay := time.Now().Truncate(24 * time.Hour)
	callsToday, err := h.client.RadioCall.Query().
		Where(radiocall.TimestampGTE(startOfDay)).
		Count(ctx)
	if err != nil {
		return nil, err
	}
	stats.CallsToday = callsToday

	// Get calls this hour
	oneHourAgo := time.Now().Add(-1 * time.Hour)
	callsThisHour, err := h.client.RadioCall.Query().
		Where(radiocall.TimestampGTE(oneHourAgo)).
		Count(ctx)
	if err != nil {
		return nil, err
	}
	stats.CallsThisHour = callsThisHour

	// Get system statistics
	systemStats, err := h.client.SystemStats.Query().All(ctx)
	if err != nil {
		return nil, err
	}
	for _, sys := range systemStats {
		label := sys.SystemID
		if sys.SystemLabel != nil {
			label = *sys.SystemLabel
		}
		stats.CallsPerSystem[label] = sys.TotalCalls
	}

	// Get top talkgroups
	talkgroupStats, err := h.client.TalkgroupStats.Query().
		Limit(20).
		All(ctx)
	if err != nil {
		return nil, err
	}
	for _, tg := range talkgroupStats {
		label := fmt.Sprintf("%s-%d", tg.SystemID, tg.Talkgroup)
		if tg.TalkgroupLabel != nil {
			label = *tg.TalkgroupLabel
		}
		stats.CallsPerTalkgroup[label] = tg.TotalCalls
	}

	return stats, nil
}