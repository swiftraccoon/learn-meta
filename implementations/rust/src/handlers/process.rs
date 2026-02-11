use axum::extract::State;
use axum::Json;

use crate::db;
use crate::error::AppError;
use crate::models::{ProcessResponse, RadioCallRequest};
use crate::AppState;

pub async fn process_call(
    State(state): State<AppState>,
    Json(data): Json<RadioCallRequest>,
) -> Result<Json<ProcessResponse>, AppError> {
    // Check for duplicate
    if let Some(tg) = data.talkgroup {
        if tg > 0 && db::check_duplicate(&state.pool, &data.system_id, data.timestamp, tg).await? {
            return Ok(Json(ProcessResponse {
                status: "error".into(),
                message: "duplicate call rejected".into(),
                call_id: None,
            }));
        }
    }

    // Statistics are updated automatically by the database trigger
    let call_id = db::insert_call(&state.pool, &data).await?;

    Ok(Json(ProcessResponse {
        status: "ok".into(),
        message: "Call processed successfully".into(),
        call_id: Some(call_id),
    }))
}
