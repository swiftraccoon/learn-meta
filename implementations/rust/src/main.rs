use axum::{routing::{get, post}, Router};
use deadpool_postgres::Pool;
use tracing_subscriber::EnvFilter;

mod config;
mod db;
mod error;
mod handlers;
mod models;

#[derive(Clone)]
pub struct AppState {
    pub pool: Pool,
}

#[tokio::main]
async fn main() {
    tracing_subscriber::fmt()
        .with_env_filter(
            EnvFilter::try_from_default_env().unwrap_or_else(|_| EnvFilter::new("info")),
        )
        .init();

    let cfg = config::Config::from_env();

    let pool = db::create_pool(&cfg).expect("Failed to create database pool");

    // Test connection
    if db::check_connection(&pool).await {
        tracing::info!("Connected to PostgreSQL database");
    } else {
        tracing::warn!("Failed to connect to database, running in degraded mode");
    }

    let state = AppState { pool };

    let app = Router::new()
        .route("/health", get(handlers::health::health_check))
        .route("/api/process", post(handlers::process::process_call))
        .route("/stats", get(handlers::stats::get_stats))
        .route("/api/calls/recent", get(handlers::recent_calls::get_recent_calls))
        .with_state(state);

    let addr = format!("0.0.0.0:{}", cfg.server_port);
    tracing::info!("Starting Rust backend server on {}", addr);

    let listener = tokio::net::TcpListener::bind(&addr).await.unwrap();
    axum::serve(listener, app).await.unwrap();
}
