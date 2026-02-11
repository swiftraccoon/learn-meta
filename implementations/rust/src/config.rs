use std::env;

pub struct Config {
    pub server_port: u16,
    pub db_host: String,
    pub db_port: u16,
    pub db_name: String,
    pub db_user: String,
    pub db_password: String,
}

impl Config {
    pub fn from_env() -> Self {
        Self {
            server_port: env::var("SERVER_PORT")
                .ok()
                .and_then(|v| v.parse().ok())
                .unwrap_or(8004),
            db_host: env::var("DB_HOST").unwrap_or_else(|_| "localhost".into()),
            db_port: env::var("DB_PORT")
                .ok()
                .and_then(|v| v.parse().ok())
                .unwrap_or(5433),
            db_name: env::var("DB_NAME").unwrap_or_else(|_| "sdrtrunk".into()),
            db_user: env::var("DB_USER").unwrap_or_else(|_| "postgres".into()),
            db_password: env::var("DB_PASSWORD").unwrap_or_else(|_| "password".into()),
        }
    }
}
