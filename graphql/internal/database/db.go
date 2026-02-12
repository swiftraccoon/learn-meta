package database

import (
	"database/sql"
	"fmt"
	"os"

	_ "github.com/lib/pq"
)

type DB struct {
	conn *sql.DB
}

func New() (*DB, error) {
	host := getEnv("DB_HOST", "localhost")
	port := getEnv("DB_PORT", "5433")
	dbname := getEnv("DB_NAME", "sdrtrunk")
	user := getEnv("DB_USER", "postgres")
	password := getEnv("DB_PASSWORD", "password")

	dsn := fmt.Sprintf("host=%s port=%s dbname=%s user=%s password=%s sslmode=disable",
		host, port, dbname, user, password)

	conn, err := sql.Open("postgres", dsn)
	if err != nil {
		return nil, err
	}

	conn.SetMaxOpenConns(25)
	conn.SetMaxIdleConns(5)

	if err := conn.Ping(); err != nil {
		return nil, err
	}

	return &DB{conn: conn}, nil
}

func (db *DB) Close() {
	if db.conn != nil {
		db.conn.Close()
	}
}

func (db *DB) IsConnected() bool {
	return db.conn != nil && db.conn.Ping() == nil
}

func (db *DB) GetRecentCalls(limit, offset int) ([]map[string]interface{}, error) {
	rows, err := db.conn.Query(
		`SELECT id, api_key, system_id, timestamp::text, talkgroup, frequency,
		source, system_label, talkgroup_label, talkgroup_group,
		talkgroup_tag, talker_alias, patches, audio_path, audio_filename,
		audio_content_type, audio_size, upload_ip::text, test_mode, created_at::text
		FROM radio_calls ORDER BY id DESC LIMIT $1 OFFSET $2`, limit, offset)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	var calls []map[string]interface{}
	for rows.Next() {
		var id int
		var apiKey, systemID, timestamp string
		var talkgroup, frequency, source, audioSize sql.NullInt64
		var systemLabel, talkgroupLabel, talkgroupGroup, talkgroupTag sql.NullString
		var talkerAlias, patches, audioPath, audioFilename sql.NullString
		var audioContentType, uploadIP, createdAt sql.NullString
		var testMode sql.NullBool

		err := rows.Scan(&id, &apiKey, &systemID, &timestamp,
			&talkgroup, &frequency, &source,
			&systemLabel, &talkgroupLabel, &talkgroupGroup,
			&talkgroupTag, &talkerAlias, &patches,
			&audioPath, &audioFilename, &audioContentType,
			&audioSize, &uploadIP, &testMode, &createdAt)
		if err != nil {
			return nil, err
		}

		call := map[string]interface{}{
			"id":        id,
			"apiKey":    apiKey,
			"systemId":  systemID,
			"timestamp": timestamp,
		}
		if talkgroup.Valid {
			call["talkgroup"] = int(talkgroup.Int64)
		}
		if frequency.Valid {
			call["frequency"] = int(frequency.Int64)
		}
		if source.Valid {
			call["source"] = int(source.Int64)
		}
		if systemLabel.Valid {
			call["systemLabel"] = systemLabel.String
		}
		if talkgroupLabel.Valid {
			call["talkgroupLabel"] = talkgroupLabel.String
		}
		if talkgroupGroup.Valid {
			call["talkgroupGroup"] = talkgroupGroup.String
		}
		if talkgroupTag.Valid {
			call["talkgroupTag"] = talkgroupTag.String
		}
		if talkerAlias.Valid {
			call["talkerAlias"] = talkerAlias.String
		}
		if patches.Valid {
			call["patches"] = patches.String
		}
		if audioPath.Valid {
			call["audioPath"] = audioPath.String
		}
		if audioFilename.Valid {
			call["audioFilename"] = audioFilename.String
		}
		if audioContentType.Valid {
			call["audioContentType"] = audioContentType.String
		}
		if audioSize.Valid {
			call["audioSize"] = int(audioSize.Int64)
		}
		if uploadIP.Valid {
			call["uploadIp"] = uploadIP.String
		}
		if testMode.Valid {
			call["testMode"] = testMode.Bool
		}
		if createdAt.Valid {
			call["createdAt"] = createdAt.String
		}

		calls = append(calls, call)
	}
	return calls, nil
}

func (db *DB) GetCall(id int) (map[string]interface{}, error) {
	rows, err := db.conn.Query(
		`SELECT id, api_key, system_id, timestamp::text, talkgroup, frequency,
		source, system_label, talkgroup_label, talkgroup_group,
		talkgroup_tag, talker_alias, patches, audio_path, audio_filename,
		audio_content_type, audio_size, upload_ip::text, test_mode, created_at::text
		FROM radio_calls WHERE id = $1`, id)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	if !rows.Next() {
		return nil, nil
	}

	var rid int
	var apiKey, systemID, timestamp string
	var talkgroup, frequency, source, audioSize sql.NullInt64
	var systemLabel, talkgroupLabel, talkgroupGroup, talkgroupTag sql.NullString
	var talkerAlias, patches, audioPath, audioFilename sql.NullString
	var audioContentType, uploadIP, createdAt sql.NullString
	var testMode sql.NullBool

	err = rows.Scan(&rid, &apiKey, &systemID, &timestamp,
		&talkgroup, &frequency, &source,
		&systemLabel, &talkgroupLabel, &talkgroupGroup,
		&talkgroupTag, &talkerAlias, &patches,
		&audioPath, &audioFilename, &audioContentType,
		&audioSize, &uploadIP, &testMode, &createdAt)
	if err != nil {
		return nil, err
	}

	call := map[string]interface{}{
		"id":        rid,
		"apiKey":    apiKey,
		"systemId":  systemID,
		"timestamp": timestamp,
	}
	if talkgroup.Valid {
		call["talkgroup"] = int(talkgroup.Int64)
	}
	if frequency.Valid {
		call["frequency"] = int(frequency.Int64)
	}
	if source.Valid {
		call["source"] = int(source.Int64)
	}
	if systemLabel.Valid {
		call["systemLabel"] = systemLabel.String
	}
	if talkgroupLabel.Valid {
		call["talkgroupLabel"] = talkgroupLabel.String
	}
	if talkgroupGroup.Valid {
		call["talkgroupGroup"] = talkgroupGroup.String
	}
	if talkgroupTag.Valid {
		call["talkgroupTag"] = talkgroupTag.String
	}
	if talkerAlias.Valid {
		call["talkerAlias"] = talkerAlias.String
	}
	if patches.Valid {
		call["patches"] = patches.String
	}
	if audioPath.Valid {
		call["audioPath"] = audioPath.String
	}
	if audioFilename.Valid {
		call["audioFilename"] = audioFilename.String
	}
	if audioContentType.Valid {
		call["audioContentType"] = audioContentType.String
	}
	if audioSize.Valid {
		call["audioSize"] = int(audioSize.Int64)
	}
	if uploadIP.Valid {
		call["uploadIp"] = uploadIP.String
	}
	if testMode.Valid {
		call["testMode"] = testMode.Bool
	}
	if createdAt.Valid {
		call["createdAt"] = createdAt.String
	}

	return call, nil
}

type Stats struct {
	TotalCalls    int
	CallsToday    int
	CallsThisHour int
}

func (db *DB) GetStatistics() (*Stats, error) {
	stats := &Stats{}

	err := db.conn.QueryRow("SELECT COUNT(*) FROM radio_calls").Scan(&stats.TotalCalls)
	if err != nil {
		return nil, err
	}

	err = db.conn.QueryRow("SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE").Scan(&stats.CallsToday)
	if err != nil {
		return nil, err
	}

	err = db.conn.QueryRow("SELECT COUNT(*) FROM radio_calls WHERE timestamp >= date_trunc('hour', NOW())").Scan(&stats.CallsThisHour)
	if err != nil {
		return nil, err
	}

	return stats, nil
}

type SystemStat struct {
	SystemID    string
	SystemLabel sql.NullString
	TotalCalls  int
	FirstSeen   sql.NullString
	LastUpdated sql.NullString
}

func (db *DB) GetSystems() ([]SystemStat, error) {
	rows, err := db.conn.Query(
		"SELECT system_id, system_label, total_calls, first_seen::text, last_updated::text FROM system_stats ORDER BY total_calls DESC")
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	var systems []SystemStat
	for rows.Next() {
		var s SystemStat
		if err := rows.Scan(&s.SystemID, &s.SystemLabel, &s.TotalCalls, &s.FirstSeen, &s.LastUpdated); err != nil {
			return nil, err
		}
		systems = append(systems, s)
	}
	return systems, nil
}

type TalkgroupStat struct {
	SystemID       string
	Talkgroup      int
	TalkgroupLabel sql.NullString
	TalkgroupGroup sql.NullString
	TotalCalls     int
	FirstSeen      sql.NullString
	LastUpdated    sql.NullString
}

func (db *DB) GetTalkgroups(systemID string) ([]TalkgroupStat, error) {
	rows, err := db.conn.Query(
		"SELECT system_id, talkgroup, talkgroup_label, talkgroup_group, total_calls, first_seen::text, last_updated::text FROM talkgroup_stats WHERE system_id = $1 ORDER BY total_calls DESC",
		systemID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	var tgs []TalkgroupStat
	for rows.Next() {
		var t TalkgroupStat
		if err := rows.Scan(&t.SystemID, &t.Talkgroup, &t.TalkgroupLabel, &t.TalkgroupGroup, &t.TotalCalls, &t.FirstSeen, &t.LastUpdated); err != nil {
			return nil, err
		}
		tgs = append(tgs, t)
	}
	return tgs, nil
}

func (db *DB) GetAllTalkgroups() ([]TalkgroupStat, error) {
	rows, err := db.conn.Query(
		"SELECT system_id, talkgroup, talkgroup_label, talkgroup_group, total_calls, first_seen::text, last_updated::text FROM talkgroup_stats ORDER BY total_calls DESC LIMIT 20")
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	var tgs []TalkgroupStat
	for rows.Next() {
		var t TalkgroupStat
		if err := rows.Scan(&t.SystemID, &t.Talkgroup, &t.TalkgroupLabel, &t.TalkgroupGroup, &t.TotalCalls, &t.FirstSeen, &t.LastUpdated); err != nil {
			return nil, err
		}
		tgs = append(tgs, t)
	}
	return tgs, nil
}

func getEnv(key, fallback string) string {
	if val := os.Getenv(key); val != "" {
		return val
	}
	return fallback
}
