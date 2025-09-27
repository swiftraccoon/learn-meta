package handlers

import (
	"context"
	"encoding/json"
	"fmt"
	"log"
	"net/http"
	"time"

	"github.com/learn-meta/radio-go/ent"
	"github.com/learn-meta/radio-go/ent/radiocall"
	"github.com/learn-meta/radio-go/ent/systemstats"
	"github.com/learn-meta/radio-go/ent/talkgroupstats"
)

// CallData represents the incoming call data from the gateway
type CallData struct {
	ApiKey           string                 `json:"apiKey"`
	SystemID         string                 `json:"systemId"`
	Timestamp        int64                  `json:"timestamp"`
	AudioFilename    *string                `json:"audioFilename,omitempty"`
	AudioContentType *string                `json:"audioContentType,omitempty"`
	AudioSize        *int                   `json:"audioSize,omitempty"`
	AudioPath        *string                `json:"audioPath,omitempty"`
	Frequency        *int64                 `json:"frequency,omitempty"`
	Talkgroup        *int                   `json:"talkgroup,omitempty"`
	Source           *int                   `json:"source,omitempty"`
	SystemLabel      *string                `json:"systemLabel,omitempty"`
	TalkgroupLabel   *string                `json:"talkgroupLabel,omitempty"`
	TalkgroupGroup   *string                `json:"talkgroupGroup,omitempty"`
	TalkgroupTag     *string                `json:"talkgroupTag,omitempty"`
	TalkerAlias      *string                `json:"talkerAlias,omitempty"`
	Patches          *string                `json:"patches,omitempty"`
	Metadata         map[string]interface{} `json:"metadata,omitempty"`
	UploadIP         *string                `json:"uploadIp,omitempty"`
	TestMode         bool                   `json:"testMode"`
}

// ProcessResponse represents the response to the gateway
type ProcessResponse struct {
	Status  string `json:"status"`
	Message string `json:"message"`
	CallID  string `json:"callId,omitempty"`
}

// ProcessHandler handles call processing requests from the gateway
type ProcessHandler struct {
	client *ent.Client
}

// NewProcessHandler creates a new process handler
func NewProcessHandler(client *ent.Client) *ProcessHandler {
	return &ProcessHandler{
		client: client,
	}
}

// ServeHTTP handles call processing requests
func (h *ProcessHandler) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if r.Method != http.MethodPost {
		http.Error(w, "Method not allowed", http.StatusMethodNotAllowed)
		return
	}

	// Check if database is available
	if h.client == nil {
		h.sendResponse(w, http.StatusServiceUnavailable, ProcessResponse{
			Status:  "error",
			Message: "Database not available",
		})
		return
	}

	// Parse JSON request body
	var callData CallData
	if err := json.NewDecoder(r.Body).Decode(&callData); err != nil {
		log.Printf("Failed to decode request: %v", err)
		h.sendResponse(w, http.StatusBadRequest, ProcessResponse{
			Status:  "error",
			Message: fmt.Sprintf("Invalid request format: %v", err),
		})
		return
	}

	// Process the call
	ctx := r.Context()
	callID, err := h.processCall(ctx, &callData)
	if err != nil {
		log.Printf("Failed to process call: %v", err)
		h.sendResponse(w, http.StatusInternalServerError, ProcessResponse{
			Status:  "error",
			Message: fmt.Sprintf("Failed to process call: %v", err),
		})
		return
	}

	// Send success response
	h.sendResponse(w, http.StatusOK, ProcessResponse{
		Status:  "ok",
		Message: "Call processed successfully",
		CallID:  fmt.Sprintf("%d", callID),
	})
}

// processCall stores the call in the database and updates statistics
func (h *ProcessHandler) processCall(ctx context.Context, data *CallData) (int, error) {
	// Start a transaction
	tx, err := h.client.Tx(ctx)
	if err != nil {
		return 0, fmt.Errorf("starting transaction: %w", err)
	}
	defer tx.Rollback()

	// Check for duplicate call
	if data.Talkgroup != nil && *data.Talkgroup > 0 {
		exists, err := tx.RadioCall.Query().
			Where(
				radiocall.SystemID(data.SystemID),
				radiocall.Timestamp(time.Unix(data.Timestamp, 0)),
				radiocall.Talkgroup(*data.Talkgroup),
			).
			Exist(ctx)
		if err != nil {
			return 0, fmt.Errorf("checking duplicate: %w", err)
		}
		if exists {
			return 0, fmt.Errorf("duplicate call rejected")
		}
	}

	// Create the radio call record
	callBuilder := tx.RadioCall.Create().
		SetAPIKey(data.ApiKey).
		SetSystemID(data.SystemID).
		SetTimestamp(time.Unix(data.Timestamp, 0)).
		SetTestMode(data.TestMode).
		SetProcessed(true).
		SetProcessingTime(time.Now())

	// Set optional fields
	if data.Talkgroup != nil {
		callBuilder.SetTalkgroup(*data.Talkgroup)
	}
	if data.Frequency != nil {
		callBuilder.SetFrequency(*data.Frequency)
	}
	if data.Source != nil {
		callBuilder.SetSource(*data.Source)
	}
	if data.SystemLabel != nil {
		callBuilder.SetSystemLabel(*data.SystemLabel)
	}
	if data.TalkgroupLabel != nil {
		callBuilder.SetTalkgroupLabel(*data.TalkgroupLabel)
	}
	if data.TalkgroupGroup != nil {
		callBuilder.SetTalkgroupGroup(*data.TalkgroupGroup)
	}
	if data.TalkgroupTag != nil {
		callBuilder.SetTalkgroupTag(*data.TalkgroupTag)
	}
	if data.TalkerAlias != nil {
		callBuilder.SetTalkerAlias(*data.TalkerAlias)
	}
	if data.Patches != nil {
		callBuilder.SetPatches(*data.Patches)
	}
	if data.AudioPath != nil {
		callBuilder.SetAudioPath(*data.AudioPath)
	}
	if data.AudioFilename != nil {
		callBuilder.SetAudioFilename(*data.AudioFilename)
	}
	if data.AudioContentType != nil {
		callBuilder.SetAudioContentType(*data.AudioContentType)
	}
	if data.AudioSize != nil {
		callBuilder.SetAudioSize(*data.AudioSize)
	}
	if data.UploadIP != nil {
		callBuilder.SetUploadIP(*data.UploadIP)
	}
	if data.Metadata != nil {
		callBuilder.SetMetadata(data.Metadata)
	}

	// Save the call
	call, err := callBuilder.Save(ctx)
	if err != nil {
		return 0, fmt.Errorf("creating call: %w", err)
	}

	// Update system statistics
	err = h.updateSystemStats(ctx, tx, data)
	if err != nil {
		return 0, fmt.Errorf("updating system stats: %w", err)
	}

	// Update talkgroup statistics if applicable
	if data.Talkgroup != nil && *data.Talkgroup > 0 {
		err = h.updateTalkgroupStats(ctx, tx, data)
		if err != nil {
			return 0, fmt.Errorf("updating talkgroup stats: %w", err)
		}
	}

	// Commit the transaction
	if err := tx.Commit(); err != nil {
		return 0, fmt.Errorf("committing transaction: %w", err)
	}

	return call.ID, nil
}

// updateSystemStats updates or creates system statistics
func (h *ProcessHandler) updateSystemStats(ctx context.Context, tx *ent.Tx, data *CallData) error {
	// Try to get existing stats
	stats, err := tx.SystemStats.Query().
		Where(systemstats.SystemID(data.SystemID)).
		Only(ctx)

	now := time.Now()
	if err != nil {
		// Create new stats if not found
		if ent.IsNotFound(err) {
			create := tx.SystemStats.Create().
				SetSystemID(data.SystemID).
				SetTotalCalls(1).
				SetFirstSeen(now).
				SetLastUpdated(now)

			if data.SystemLabel != nil {
				create.SetSystemLabel(*data.SystemLabel)
			}

			_, err = create.Save(ctx)
			return err
		}
		return err
	}

	// Update existing stats
	update := tx.SystemStats.UpdateOne(stats).
		SetTotalCalls(stats.TotalCalls + 1).
		SetLastUpdated(now)

	if data.SystemLabel != nil && stats.SystemLabel == nil {
		update.SetSystemLabel(*data.SystemLabel)
	}

	_, err = update.Save(ctx)
	return err
}

// updateTalkgroupStats updates or creates talkgroup statistics
func (h *ProcessHandler) updateTalkgroupStats(ctx context.Context, tx *ent.Tx, data *CallData) error {
	if data.Talkgroup == nil {
		return nil
	}

	// Try to get existing stats
	stats, err := tx.TalkgroupStats.Query().
		Where(
			talkgroupstats.SystemID(data.SystemID),
			talkgroupstats.Talkgroup(*data.Talkgroup),
		).
		Only(ctx)

	now := time.Now()
	if err != nil {
		// Create new stats if not found
		if ent.IsNotFound(err) {
			create := tx.TalkgroupStats.Create().
				SetSystemID(data.SystemID).
				SetTalkgroup(*data.Talkgroup).
				SetTotalCalls(1).
				SetFirstSeen(now).
				SetLastUpdated(now)

			if data.TalkgroupLabel != nil {
				create.SetTalkgroupLabel(*data.TalkgroupLabel)
			}
			if data.TalkgroupGroup != nil {
				create.SetTalkgroupGroup(*data.TalkgroupGroup)
			}

			_, err = create.Save(ctx)
			return err
		}
		return err
	}

	// Update existing stats
	update := tx.TalkgroupStats.UpdateOne(stats).
		SetTotalCalls(stats.TotalCalls + 1).
		SetLastUpdated(now)

	if data.TalkgroupLabel != nil && stats.TalkgroupLabel == nil {
		update.SetTalkgroupLabel(*data.TalkgroupLabel)
	}
	if data.TalkgroupGroup != nil && stats.TalkgroupGroup == nil {
		update.SetTalkgroupGroup(*data.TalkgroupGroup)
	}

	_, err = update.Save(ctx)
	return err
}

// sendResponse sends a JSON response
func (h *ProcessHandler) sendResponse(w http.ResponseWriter, statusCode int, response ProcessResponse) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(statusCode)
	json.NewEncoder(w).Encode(response)
}