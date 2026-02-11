package handlers

import (
	"context"
	"encoding/json"
	"net/http"
	"strconv"
	"time"

	"github.com/learn-meta/radio-go/ent"
	"github.com/learn-meta/radio-go/ent/radiocall"
)

type RecentCallsResponse struct {
	Calls  []CallEntry `json:"calls"`
	Count  int         `json:"count"`
	Limit  int         `json:"limit"`
	Offset int         `json:"offset"`
}

type CallEntry struct {
	ID               int     `json:"id"`
	APIKey           string  `json:"apiKey"`
	SystemID         string  `json:"systemId"`
	Timestamp        string  `json:"timestamp"`
	Talkgroup        *int    `json:"talkgroup,omitempty"`
	Frequency        *int64  `json:"frequency,omitempty"`
	Source           *int    `json:"source,omitempty"`
	SystemLabel      *string `json:"systemLabel,omitempty"`
	TalkgroupLabel   *string `json:"talkgroupLabel,omitempty"`
	TalkgroupGroup   *string `json:"talkgroupGroup,omitempty"`
	TalkgroupTag     *string `json:"talkgroupTag,omitempty"`
	TalkerAlias      *string `json:"talkerAlias,omitempty"`
	Patches          *string `json:"patches,omitempty"`
	AudioPath        *string `json:"audioPath,omitempty"`
	AudioFilename    *string `json:"audioFilename,omitempty"`
	AudioContentType *string `json:"audioContentType,omitempty"`
	AudioSize        *int    `json:"audioSize,omitempty"`
	UploadIP         *string `json:"uploadIp,omitempty"`
	TestMode         bool    `json:"testMode"`
}

type RecentCallsHandler struct {
	client *ent.Client
}

func NewRecentCallsHandler(client *ent.Client) *RecentCallsHandler {
	return &RecentCallsHandler{client: client}
}

func (h *RecentCallsHandler) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if h.client == nil {
		w.WriteHeader(http.StatusServiceUnavailable)
		json.NewEncoder(w).Encode(map[string]string{"error": "Database not available"})
		return
	}

	limit := 50
	offset := 0
	if l := r.URL.Query().Get("limit"); l != "" {
		if v, err := strconv.Atoi(l); err == nil && v > 0 && v <= 500 {
			limit = v
		}
	}
	if o := r.URL.Query().Get("offset"); o != "" {
		if v, err := strconv.Atoi(o); err == nil && v >= 0 {
			offset = v
		}
	}

	ctx, cancel := context.WithTimeout(r.Context(), 5*time.Second)
	defer cancel()

	calls, err := h.client.RadioCall.Query().
		Order(ent.Desc(radiocall.FieldID)).
		Limit(limit).
		Offset(offset).
		All(ctx)
	if err != nil {
		w.WriteHeader(http.StatusInternalServerError)
		json.NewEncoder(w).Encode(map[string]string{"error": err.Error()})
		return
	}

	entries := make([]CallEntry, 0, len(calls))
	for _, c := range calls {
		entry := CallEntry{
			ID:        c.ID,
			APIKey:    c.APIKey,
			SystemID:  c.SystemID,
			Timestamp: c.Timestamp.Format(time.RFC3339),
			TestMode:  c.TestMode,
		}
		if c.Talkgroup != nil {
			entry.Talkgroup = c.Talkgroup
		}
		if c.Frequency != nil {
			entry.Frequency = c.Frequency
		}
		if c.Source != nil {
			entry.Source = c.Source
		}
		if c.SystemLabel != nil {
			entry.SystemLabel = c.SystemLabel
		}
		if c.TalkgroupLabel != nil {
			entry.TalkgroupLabel = c.TalkgroupLabel
		}
		if c.TalkgroupGroup != nil {
			entry.TalkgroupGroup = c.TalkgroupGroup
		}
		if c.TalkgroupTag != nil {
			entry.TalkgroupTag = c.TalkgroupTag
		}
		if c.TalkerAlias != nil {
			entry.TalkerAlias = c.TalkerAlias
		}
		if c.Patches != nil {
			entry.Patches = c.Patches
		}
		if c.AudioPath != nil {
			entry.AudioPath = c.AudioPath
		}
		if c.AudioFilename != nil {
			entry.AudioFilename = c.AudioFilename
		}
		if c.AudioContentType != nil {
			entry.AudioContentType = c.AudioContentType
		}
		if c.AudioSize != nil {
			entry.AudioSize = c.AudioSize
		}
		if c.UploadIP != nil {
			entry.UploadIP = c.UploadIP
		}
		entries = append(entries, entry)
	}

	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(RecentCallsResponse{
		Calls:  entries,
		Count:  len(entries),
		Limit:  limit,
		Offset: offset,
	})
}
