use axum::extract::State;
use axum::Json;
use std::collections::HashMap;

use crate::db;
use crate::models::HealthResponse;
use crate::AppState;

pub async fn health_check(State(state): State<AppState>) -> Json<HealthResponse> {
    let mut details = HashMap::new();

    if db::check_connection(&state.pool).await {
        match db::get_call_count(&state.pool).await {
            Ok(count) => {
                details.insert("total_calls".into(), count.to_string());
                Json(HealthResponse {
                    status: "healthy".into(),
                    timestamp: chrono::Utc::now().timestamp(),
                    version: "1.0.0".into(),
                    database_status: "connected".into(),
                    details: Some(details),
                })
            }
            Err(e) => {
                details.insert("database_error".into(), e.to_string());
                Json(HealthResponse {
                    status: "degraded".into(),
                    timestamp: chrono::Utc::now().timestamp(),
                    version: "1.0.0".into(),
                    database_status: "error".into(),
                    details: Some(details),
                })
            }
        }
    } else {
        Json(HealthResponse {
            status: "healthy".into(),
            timestamp: chrono::Utc::now().timestamp(),
            version: "1.0.0".into(),
            database_status: "not_configured".into(),
            details: None,
        })
    }
}
