use serde::{Deserialize, Serialize};
use std::collections::HashMap;

#[derive(Debug, Deserialize)]
#[serde(rename_all = "camelCase")]
#[allow(dead_code)]
pub struct RadioCallRequest {
    pub api_key: String,
    pub system_id: String,
    pub timestamp: i64,
    pub audio_filename: Option<String>,
    pub audio_content_type: Option<String>,
    pub audio_size: Option<i32>,
    pub audio_path: Option<String>,
    pub frequency: Option<i64>,
    pub talkgroup: Option<i32>,
    pub source: Option<i32>,
    pub system_label: Option<String>,
    pub talkgroup_label: Option<String>,
    pub talkgroup_group: Option<String>,
    pub talkgroup_tag: Option<String>,
    pub talker_alias: Option<String>,
    pub patches: Option<String>,
    pub metadata: Option<serde_json::Value>,
    pub upload_ip: Option<String>,
    #[serde(default)]
    pub test_mode: bool,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ProcessResponse {
    pub status: String,
    pub message: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub call_id: Option<String>,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct HealthResponse {
    pub status: String,
    pub timestamp: i64,
    pub version: String,
    pub database_status: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub details: Option<HashMap<String, String>>,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct StatsResponse {
    pub total_calls: i64,
    pub calls_today: i64,
    pub calls_this_hour: i64,
    pub calls_per_system: HashMap<String, i64>,
    pub calls_per_talkgroup: HashMap<String, i64>,
    pub last_updated: i64,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RecentCallsResponse {
    pub calls: Vec<RadioCallRow>,
    pub count: usize,
    pub limit: i64,
    pub offset: i64,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RadioCallRow {
    pub id: i32,
    pub api_key: String,
    pub system_id: String,
    pub timestamp: String,
    pub talkgroup: Option<i32>,
    pub frequency: Option<i64>,
    pub source: Option<i32>,
    pub system_label: Option<String>,
    pub talkgroup_label: Option<String>,
    pub talkgroup_group: Option<String>,
    pub talkgroup_tag: Option<String>,
    pub talker_alias: Option<String>,
    pub patches: Option<String>,
    pub audio_path: Option<String>,
    pub audio_filename: Option<String>,
    pub audio_content_type: Option<String>,
    pub audio_size: Option<i32>,
    pub upload_ip: Option<String>,
    pub test_mode: Option<bool>,
}
