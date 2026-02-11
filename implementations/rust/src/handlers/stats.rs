use axum::extract::State;
use axum::Json;

use crate::db;
use crate::error::AppError;
use crate::models::StatsResponse;
use crate::AppState;

pub async fn get_stats(
    State(state): State<AppState>,
) -> Result<Json<StatsResponse>, AppError> {
    let stats = db::get_statistics(&state.pool).await?;
    Ok(Json(stats))
}
