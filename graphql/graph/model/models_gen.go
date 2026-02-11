package model

type RadioCall struct {
	ID               string  `json:"id"`
	APIKey           string  `json:"apiKey"`
	SystemID         string  `json:"systemId"`
	Timestamp        string  `json:"timestamp"`
	Talkgroup        *int    `json:"talkgroup,omitempty"`
	Frequency        *int    `json:"frequency,omitempty"`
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
	TestMode         *bool   `json:"testMode,omitempty"`
	CreatedAt        *string `json:"createdAt,omitempty"`
}

type CallStats struct {
	TotalCalls   int                  `json:"totalCalls"`
	CallsToday   int                  `json:"callsToday"`
	CallsThisHour int                 `json:"callsThisHour"`
	Systems      []*SystemCallCount   `json:"systems"`
	Talkgroups   []*TalkgroupCallCount `json:"talkgroups"`
}

type SystemCallCount struct {
	SystemID   string  `json:"systemId"`
	Label      *string `json:"label,omitempty"`
	TotalCalls int     `json:"totalCalls"`
}

type TalkgroupCallCount struct {
	SystemID   string  `json:"systemId"`
	Talkgroup  int     `json:"talkgroup"`
	Label      *string `json:"label,omitempty"`
	Group      *string `json:"group,omitempty"`
	TotalCalls int     `json:"totalCalls"`
}

type SystemInfo struct {
	SystemID    string  `json:"systemId"`
	SystemLabel *string `json:"systemLabel,omitempty"`
	TotalCalls  int     `json:"totalCalls"`
	FirstSeen   *string `json:"firstSeen,omitempty"`
	LastUpdated *string `json:"lastUpdated,omitempty"`
}

type TalkgroupInfo struct {
	SystemID       string  `json:"systemId"`
	Talkgroup      int     `json:"talkgroup"`
	TalkgroupLabel *string `json:"talkgroupLabel,omitempty"`
	TalkgroupGroup *string `json:"talkgroupGroup,omitempty"`
	TotalCalls     int     `json:"totalCalls"`
	FirstSeen      *string `json:"firstSeen,omitempty"`
	LastUpdated    *string `json:"lastUpdated,omitempty"`
}

type HealthStatus struct {
	Status         string `json:"status"`
	DatabaseStatus string `json:"databaseStatus"`
	Timestamp      string `json:"timestamp"`
	Version        string `json:"version"`
}
