use deadpool_postgres::{Config as PoolConfig, Pool, Runtime};
use tokio_postgres::NoTls;
use std::collections::HashMap;

use crate::config::Config;
use crate::error::AppError;
use crate::models::RadioCallRow;

pub fn create_pool(config: &Config) -> Result<Pool, AppError> {
    let mut cfg = PoolConfig::new();
    cfg.host = Some(config.db_host.clone());
    cfg.port = Some(config.db_port);
    cfg.dbname = Some(config.db_name.clone());
    cfg.user = Some(config.db_user.clone());
    cfg.password = Some(config.db_password.clone());

    cfg.create_pool(Some(Runtime::Tokio1), NoTls)
        .map_err(|e| AppError::Database(e.to_string()))
}

pub async fn check_connection(pool: &Pool) -> bool {
    match pool.get().await {
        Ok(client) => client.query_one("SELECT 1", &[]).await.is_ok(),
        Err(_) => false,
    }
}

pub async fn get_call_count(pool: &Pool) -> Result<i64, AppError> {
    let client = pool.get().await?;
    let row = client.query_one("SELECT COUNT(*) FROM radio_calls", &[]).await?;
    Ok(row.get::<_, i64>(0))
}

pub async fn check_duplicate(
    pool: &Pool,
    system_id: &str,
    timestamp: i64,
    talkgroup: i32,
) -> Result<bool, AppError> {
    let client = pool.get().await?;
    let row = client
        .query_one(
            "SELECT EXISTS(SELECT 1 FROM radio_calls \
             WHERE system_id = $1 AND timestamp = to_timestamp($2::double precision) AND talkgroup = $3)",
            &[&system_id, &(timestamp as f64), &talkgroup],
        )
        .await?;
    Ok(row.get::<_, bool>(0))
}

pub async fn insert_call(
    pool: &Pool,
    data: &crate::models::RadioCallRequest,
) -> Result<String, AppError> {
    let client = pool.get().await?;

    // Build dynamic insert with indexed params
    let api_key = &data.api_key;
    let system_id = &data.system_id;
    let ts = data.timestamp as f64;

    let mut col_vec: Vec<&str> = vec!["api_key", "system_id", "timestamp", "processed", "processing_time"];
    let mut sql_vec: Vec<String> = vec!["$1".into(), "$2".into(), "to_timestamp($3::double precision)".into(), "true".into(), "NOW()".into()];
    let mut idx: i32 = 4;

    let mut params: Vec<&(dyn tokio_postgres::types::ToSql + Sync)> = Vec::new();
    params.push(api_key);
    params.push(system_id);
    params.push(&ts);

    if let Some(ref v) = data.talkgroup {
        col_vec.push("talkgroup");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.frequency {
        col_vec.push("frequency");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.source {
        col_vec.push("source");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.system_label {
        col_vec.push("system_label");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.talkgroup_label {
        col_vec.push("talkgroup_label");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.talkgroup_group {
        col_vec.push("talkgroup_group");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.talkgroup_tag {
        col_vec.push("talkgroup_tag");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.talker_alias {
        col_vec.push("talker_alias");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.patches {
        col_vec.push("patches");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.audio_path {
        col_vec.push("audio_path");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.audio_filename {
        col_vec.push("audio_filename");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.audio_content_type {
        col_vec.push("audio_content_type");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.audio_size {
        col_vec.push("audio_size");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }
    if let Some(ref v) = data.upload_ip {
        col_vec.push("upload_ip");
        sql_vec.push(format!("${}", idx));
        idx += 1;
        params.push(v);
    }

    col_vec.push("test_mode");
    sql_vec.push(format!("${}", idx));
    params.push(&data.test_mode);

    let query = format!(
        "INSERT INTO radio_calls ({}) VALUES ({}) RETURNING id",
        col_vec.join(", "),
        sql_vec.join(", "),
    );

    let row = client.query_one(&query as &str, &params).await?;
    let id: i32 = row.get(0);
    Ok(id.to_string())
}

pub async fn get_recent_calls(
    pool: &Pool,
    limit: i64,
    offset: i64,
) -> Result<Vec<RadioCallRow>, AppError> {
    let client = pool.get().await?;
    let rows = client
        .query(
            "SELECT id, api_key, system_id, timestamp::text, talkgroup, frequency, \
             source, system_label, talkgroup_label, talkgroup_group, \
             talkgroup_tag, talker_alias, patches, audio_path, audio_filename, \
             audio_content_type, audio_size, upload_ip::text, test_mode \
             FROM radio_calls ORDER BY id DESC LIMIT $1 OFFSET $2",
            &[&limit, &offset],
        )
        .await?;

    let calls = rows
        .iter()
        .map(|row| RadioCallRow {
            id: row.get(0),
            api_key: row.get(1),
            system_id: row.get(2),
            timestamp: row.get(3),
            talkgroup: row.get(4),
            frequency: row.get(5),
            source: row.get(6),
            system_label: row.get(7),
            talkgroup_label: row.get(8),
            talkgroup_group: row.get(9),
            talkgroup_tag: row.get(10),
            talker_alias: row.get(11),
            patches: row.get(12),
            audio_path: row.get(13),
            audio_filename: row.get(14),
            audio_content_type: row.get(15),
            audio_size: row.get(16),
            upload_ip: row.get(17),
            test_mode: row.get(18),
        })
        .collect();

    Ok(calls)
}

pub async fn get_statistics(pool: &Pool) -> Result<crate::models::StatsResponse, AppError> {
    let client = pool.get().await?;

    let total: i64 = client
        .query_one("SELECT COUNT(*) FROM radio_calls", &[])
        .await?
        .get(0);

    let today: i64 = client
        .query_one(
            "SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE",
            &[],
        )
        .await?
        .get(0);

    let this_hour: i64 = client
        .query_one(
            "SELECT COUNT(*) FROM radio_calls WHERE timestamp >= date_trunc('hour', NOW())",
            &[],
        )
        .await?
        .get(0);

    let mut calls_per_system = HashMap::new();
    let sys_rows = client
        .query(
            "SELECT COALESCE(system_label, system_id), total_calls \
             FROM system_stats ORDER BY total_calls DESC",
            &[],
        )
        .await?;
    for row in sys_rows {
        let label: String = row.get(0);
        let count: i64 = row.get(1);
        calls_per_system.insert(label, count);
    }

    let mut calls_per_talkgroup = HashMap::new();
    let tg_rows = client
        .query(
            "SELECT COALESCE(talkgroup_label, system_id || '-' || talkgroup), total_calls \
             FROM talkgroup_stats ORDER BY total_calls DESC LIMIT 20",
            &[],
        )
        .await?;
    for row in tg_rows {
        let label: String = row.get(0);
        let count: i64 = row.get(1);
        calls_per_talkgroup.insert(label, count);
    }

    Ok(crate::models::StatsResponse {
        total_calls: total,
        calls_today: today,
        calls_this_hour: this_hour,
        calls_per_system,
        calls_per_talkgroup,
        last_updated: chrono::Utc::now().timestamp(),
    })
}
