use axum::extract::{Query, State};
use axum::Json;
use serde::Deserialize;

use crate::db;
use crate::error::AppError;
use crate::models::RecentCallsResponse;
use crate::AppState;

#[derive(Debug, Deserialize)]
pub struct Pagination {
    #[serde(default = "default_limit")]
    pub limit: i64,
    #[serde(default)]
    pub offset: i64,
}

fn default_limit() -> i64 {
    50
}

pub async fn get_recent_calls(
    State(state): State<AppState>,
    Query(pagination): Query<Pagination>,
) -> Result<Json<RecentCallsResponse>, AppError> {
    let limit = pagination.limit.clamp(1, 500);
    let offset = pagination.offset.max(0);

    let calls = db::get_recent_calls(&state.pool, limit, offset).await?;
    let count = calls.len();

    Ok(Json(RecentCallsResponse {
        calls,
        count,
        limit,
        offset,
    }))
}
