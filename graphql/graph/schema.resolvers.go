package graph

import (
	"context"
	"fmt"
	"strconv"
	"time"

	"github.com/learn-meta/graphql-gateway/graph/model"
)

func (r *Resolver) Query() QueryResolver {
	return &queryResolver{r}
}

type QueryResolver interface {
	RecentCalls(ctx context.Context, limit *int, offset *int) ([]*model.RadioCall, error)
	Call(ctx context.Context, id string) (*model.RadioCall, error)
	Statistics(ctx context.Context) (*model.CallStats, error)
	Systems(ctx context.Context) ([]*model.SystemInfo, error)
	Talkgroups(ctx context.Context, systemID string) ([]*model.TalkgroupInfo, error)
	Health(ctx context.Context) (*model.HealthStatus, error)
}

type queryResolver struct{ *Resolver }

func (r *queryResolver) RecentCalls(ctx context.Context, limit *int, offset *int) ([]*model.RadioCall, error) {
	l := 50
	o := 0
	if limit != nil {
		l = *limit
	}
	if offset != nil {
		o = *offset
	}

	rows, err := r.DB.GetRecentCalls(l, o)
	if err != nil {
		return nil, err
	}

	var calls []*model.RadioCall
	for _, row := range rows {
		call := &model.RadioCall{
			ID:        fmt.Sprintf("%v", row["id"]),
			APIKey:    row["apiKey"].(string),
			SystemID:  row["systemId"].(string),
			Timestamp: row["timestamp"].(string),
		}
		if v, ok := row["talkgroup"]; ok {
			i := v.(int)
			call.Talkgroup = &i
		}
		if v, ok := row["frequency"]; ok {
			i := v.(int)
			call.Frequency = &i
		}
		if v, ok := row["source"]; ok {
			i := v.(int)
			call.Source = &i
		}
		if v, ok := row["systemLabel"]; ok {
			s := v.(string)
			call.SystemLabel = &s
		}
		if v, ok := row["talkgroupLabel"]; ok {
			s := v.(string)
			call.TalkgroupLabel = &s
		}
		if v, ok := row["talkgroupGroup"]; ok {
			s := v.(string)
			call.TalkgroupGroup = &s
		}
		if v, ok := row["talkgroupTag"]; ok {
			s := v.(string)
			call.TalkgroupTag = &s
		}
		if v, ok := row["talkerAlias"]; ok {
			s := v.(string)
			call.TalkerAlias = &s
		}
		if v, ok := row["patches"]; ok {
			s := v.(string)
			call.Patches = &s
		}
		if v, ok := row["audioPath"]; ok {
			s := v.(string)
			call.AudioPath = &s
		}
		if v, ok := row["audioFilename"]; ok {
			s := v.(string)
			call.AudioFilename = &s
		}
		if v, ok := row["audioContentType"]; ok {
			s := v.(string)
			call.AudioContentType = &s
		}
		if v, ok := row["audioSize"]; ok {
			i := v.(int)
			call.AudioSize = &i
		}
		if v, ok := row["uploadIp"]; ok {
			s := v.(string)
			call.UploadIP = &s
		}
		if v, ok := row["testMode"]; ok {
			b := v.(bool)
			call.TestMode = &b
		}
		if v, ok := row["createdAt"]; ok {
			s := v.(string)
			call.CreatedAt = &s
		}
		calls = append(calls, call)
	}
	return calls, nil
}

func (r *queryResolver) Call(ctx context.Context, id string) (*model.RadioCall, error) {
	idInt, err := strconv.Atoi(id)
	if err != nil {
		return nil, fmt.Errorf("invalid call ID")
	}

	row, err := r.DB.GetCall(idInt)
	if err != nil {
		return nil, err
	}
	if row == nil {
		return nil, nil
	}

	call := &model.RadioCall{
		ID:        fmt.Sprintf("%v", row["id"]),
		APIKey:    row["apiKey"].(string),
		SystemID:  row["systemId"].(string),
		Timestamp: row["timestamp"].(string),
	}
	if v, ok := row["talkgroup"]; ok {
		i := v.(int)
		call.Talkgroup = &i
	}
	if v, ok := row["systemLabel"]; ok {
		s := v.(string)
		call.SystemLabel = &s
	}
	if v, ok := row["talkgroupLabel"]; ok {
		s := v.(string)
		call.TalkgroupLabel = &s
	}
	if v, ok := row["createdAt"]; ok {
		s := v.(string)
		call.CreatedAt = &s
	}
	return call, nil
}

func (r *queryResolver) Statistics(ctx context.Context) (*model.CallStats, error) {
	stats, err := r.DB.GetStatistics()
	if err != nil {
		return nil, err
	}

	result := &model.CallStats{
		TotalCalls:   stats.TotalCalls,
		CallsToday:   stats.CallsToday,
		CallsThisHour: stats.CallsThisHour,
	}

	systems, err := r.DB.GetSystems()
	if err != nil {
		return nil, err
	}
	for _, s := range systems {
		sc := &model.SystemCallCount{
			SystemID:   s.SystemID,
			TotalCalls: s.TotalCalls,
		}
		if s.SystemLabel.Valid {
			sc.Label = &s.SystemLabel.String
		}
		result.Systems = append(result.Systems, sc)
	}

	return result, nil
}

func (r *queryResolver) Systems(ctx context.Context) ([]*model.SystemInfo, error) {
	systems, err := r.DB.GetSystems()
	if err != nil {
		return nil, err
	}

	var result []*model.SystemInfo
	for _, s := range systems {
		si := &model.SystemInfo{
			SystemID:   s.SystemID,
			TotalCalls: s.TotalCalls,
		}
		if s.SystemLabel.Valid {
			si.SystemLabel = &s.SystemLabel.String
		}
		if s.FirstSeen.Valid {
			si.FirstSeen = &s.FirstSeen.String
		}
		if s.LastUpdated.Valid {
			si.LastUpdated = &s.LastUpdated.String
		}
		result = append(result, si)
	}
	return result, nil
}

func (r *queryResolver) Talkgroups(ctx context.Context, systemID string) ([]*model.TalkgroupInfo, error) {
	tgs, err := r.DB.GetTalkgroups(systemID)
	if err != nil {
		return nil, err
	}

	var result []*model.TalkgroupInfo
	for _, t := range tgs {
		ti := &model.TalkgroupInfo{
			SystemID:   t.SystemID,
			Talkgroup:  t.Talkgroup,
			TotalCalls: t.TotalCalls,
		}
		if t.TalkgroupLabel.Valid {
			ti.TalkgroupLabel = &t.TalkgroupLabel.String
		}
		if t.TalkgroupGroup.Valid {
			ti.TalkgroupGroup = &t.TalkgroupGroup.String
		}
		if t.FirstSeen.Valid {
			ti.FirstSeen = &t.FirstSeen.String
		}
		if t.LastUpdated.Valid {
			ti.LastUpdated = &t.LastUpdated.String
		}
		result = append(result, ti)
	}
	return result, nil
}

func (r *queryResolver) Health(ctx context.Context) (*model.HealthStatus, error) {
	dbStatus := "disconnected"
	status := "degraded"

	if r.DB != nil && r.DB.IsConnected() {
		dbStatus = "connected"
		status = "healthy"
	}

	return &model.HealthStatus{
		Status:         status,
		DatabaseStatus: dbStatus,
		Timestamp:      time.Now().Format(time.RFC3339),
		Version:        "1.0.0",
	}, nil
}
