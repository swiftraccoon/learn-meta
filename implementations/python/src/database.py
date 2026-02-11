import logging
from contextlib import contextmanager
from typing import Optional, List, Dict, Any

import psycopg2
from psycopg2 import pool
from psycopg2.extras import RealDictCursor

from .config import config

logger = logging.getLogger(__name__)


class Database:
    def __init__(self):
        self._pool: Optional[pool.ThreadedConnectionPool] = None

    def connect(self) -> bool:
        try:
            self._pool = pool.ThreadedConnectionPool(
                minconn=config.DB_POOL_MIN,
                maxconn=config.DB_POOL_MAX,
                host=config.DB_HOST,
                port=config.DB_PORT,
                dbname=config.DB_NAME,
                user=config.DB_USER,
                password=config.DB_PASSWORD,
            )
            logger.info("Connected to PostgreSQL database")
            return True
        except Exception as e:
            logger.error("Failed to connect to database: %s", e)
            return False

    def disconnect(self):
        if self._pool:
            self._pool.closeall()
            self._pool = None

    @contextmanager
    def get_conn(self):
        conn = self._pool.getconn()
        try:
            yield conn
            conn.commit()
        except Exception:
            conn.rollback()
            raise
        finally:
            self._pool.putconn(conn)

    def is_connected(self) -> bool:
        if not self._pool:
            return False
        try:
            with self.get_conn() as conn:
                with conn.cursor() as cur:
                    cur.execute("SELECT 1")
            return True
        except Exception:
            return False

    def get_call_count(self) -> int:
        with self.get_conn() as conn:
            with conn.cursor() as cur:
                cur.execute("SELECT COUNT(*) FROM radio_calls")
                return cur.fetchone()[0]

    def check_duplicate(self, system_id: str, timestamp: int, talkgroup: int) -> bool:
        with self.get_conn() as conn:
            with conn.cursor() as cur:
                cur.execute(
                    "SELECT EXISTS(SELECT 1 FROM radio_calls "
                    "WHERE system_id = %s AND timestamp = to_timestamp(%s) AND talkgroup = %s)",
                    (system_id, timestamp, talkgroup),
                )
                return cur.fetchone()[0]

    def insert_call(self, data: Dict[str, Any]) -> str:
        columns = ["api_key", "system_id", "timestamp", "processed", "processing_time"]
        values = [data["apiKey"], data["systemId"], f"to_timestamp({data['timestamp']})", True, "NOW()"]
        placeholders = ["%s", "%s", f"to_timestamp(%s)", "true", "NOW()"]

        field_map = {
            "talkgroup": ("talkgroup", "%s"),
            "frequency": ("frequency", "%s"),
            "source": ("source", "%s"),
            "systemLabel": ("system_label", "%s"),
            "talkgroupLabel": ("talkgroup_label", "%s"),
            "talkgroupGroup": ("talkgroup_group", "%s"),
            "talkgroupTag": ("talkgroup_tag", "%s"),
            "talkerAlias": ("talker_alias", "%s"),
            "patches": ("patches", "%s"),
            "audioPath": ("audio_path", "%s"),
            "audioFilename": ("audio_filename", "%s"),
            "audioContentType": ("audio_content_type", "%s"),
            "audioSize": ("audio_size", "%s"),
            "uploadIp": ("upload_ip", "%s"),
            "testMode": ("test_mode", "%s"),
        }

        param_values = [data["apiKey"], data["systemId"], data["timestamp"]]

        for json_key, (col_name, ph) in field_map.items():
            if json_key in data and data[json_key] is not None:
                columns.append(col_name)
                placeholders.append(ph)
                param_values.append(data[json_key])

        # Build INSERT with parameterized query
        col_str = ", ".join(columns)
        # Fix: the timestamp and processing_time are SQL expressions, not params
        # Rebuild properly
        cols = ["api_key", "system_id", "timestamp", "processed", "processing_time"]
        sql_parts = ["%s", "%s", "to_timestamp(%s)", "true", "NOW()"]
        params = [data["apiKey"], data["systemId"], data["timestamp"]]

        for json_key, (col_name, _) in field_map.items():
            if json_key in data and data[json_key] is not None:
                cols.append(col_name)
                sql_parts.append("%s")
                params.append(data[json_key])

        query = (
            f"INSERT INTO radio_calls ({', '.join(cols)}) "
            f"VALUES ({', '.join(sql_parts)}) RETURNING id"
        )

        with self.get_conn() as conn:
            with conn.cursor() as cur:
                cur.execute(query, params)
                row = cur.fetchone()
                return str(row[0])

    def get_recent_calls(self, limit: int = 50, offset: int = 0) -> List[Dict[str, Any]]:
        with self.get_conn() as conn:
            with conn.cursor(cursor_factory=RealDictCursor) as cur:
                cur.execute(
                    "SELECT id, api_key, system_id, timestamp, talkgroup, frequency, "
                    "source, system_label, talkgroup_label, talkgroup_group, "
                    "talkgroup_tag, talker_alias, patches, audio_path, audio_filename, "
                    "audio_content_type, audio_size, upload_ip, test_mode, created_at "
                    "FROM radio_calls ORDER BY id DESC LIMIT %s OFFSET %s",
                    (limit, offset),
                )
                rows = cur.fetchall()
                return [dict(row) for row in rows]

    def get_statistics(self) -> Dict[str, Any]:
        stats: Dict[str, Any] = {
            "totalCalls": 0,
            "callsToday": 0,
            "callsThisHour": 0,
            "callsPerSystem": {},
            "callsPerTalkgroup": {},
        }

        with self.get_conn() as conn:
            with conn.cursor() as cur:
                cur.execute("SELECT COUNT(*) FROM radio_calls")
                stats["totalCalls"] = cur.fetchone()[0]

                cur.execute(
                    "SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE"
                )
                stats["callsToday"] = cur.fetchone()[0]

                cur.execute(
                    "SELECT COUNT(*) FROM radio_calls "
                    "WHERE timestamp >= date_trunc('hour', NOW())"
                )
                stats["callsThisHour"] = cur.fetchone()[0]

                cur.execute(
                    "SELECT COALESCE(system_label, system_id) as label, total_calls "
                    "FROM system_stats ORDER BY total_calls DESC"
                )
                for row in cur.fetchall():
                    stats["callsPerSystem"][row[0]] = row[1]

                cur.execute(
                    "SELECT COALESCE(talkgroup_label, system_id || '-' || talkgroup) as label, "
                    "total_calls FROM talkgroup_stats ORDER BY total_calls DESC LIMIT 20"
                )
                for row in cur.fetchall():
                    stats["callsPerTalkgroup"][row[0]] = row[1]

        return stats


db = Database()
