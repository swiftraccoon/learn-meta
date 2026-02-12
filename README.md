# learn-meta: SDRTrunk Radio API

A multi-language SDRTrunk radio API system built with Meta open-source technologies. Four backend implementations (Go, C++, Python, Rust) share the same PostgreSQL schema and API contract, fronted by a Proxygen HTTP gateway and a GraphQL gateway powering a React dashboard.

## Architecture

```
SDRTrunk --> Proxygen Gateway (C++, port 8080)
                |
                +--> Go Backend     (port 8001)
                +--> C++ Backend    (port 8002)
                +--> Python Backend (port 8003)
                +--> Rust Backend   (port 8004)
                          |
                    PostgreSQL (port 5432/5433)
                          |
              GraphQL Gateway (Go, port 8005)
                          |
              React Dashboard (port 3000)
```

## Quick Start

### Docker Compose (recommended)

```bash
docker-compose up --build
```

This starts PostgreSQL, Go/Python/Rust backends, GraphQL gateway, and the React dashboard. Visit `http://localhost:3000` for the dashboard and `http://localhost:8005/playground` for the GraphQL playground.

### Local Development

1. Start PostgreSQL:
```bash
podman run -d --name postgres \
  -e POSTGRES_PASSWORD=password \
  -e POSTGRES_DB=sdrtrunk \
  -p 5433:5432 \
  postgres:15
```

2. Apply schema:
```bash
psql -h localhost -p 5433 -U postgres -d sdrtrunk < schema/database.sql
```

3. Start a backend (pick one):
```bash
# Go
cd implementations/go && go run cmd/server/main.go

# Python
cd implementations/python && pip install -r requirements.txt && python -m src.main

# Rust
cd implementations/rust && cargo run

# GraphQL Gateway
cd graphql && go run server.go
```

4. Start the dashboard:
```bash
cd dashboard && npm install && npm run dev
```

## Backend API

All four backends implement the same HTTP API:

### `GET /health`
Returns server health status and database connectivity.

```json
{
  "status": "ok",
  "database": "connected",
  "total_calls": 42
}
```

### `POST /api/process`
Process a radio call upload. Accepts JSON with call metadata.

**Required fields:** `apiKey`, `systemId`, `timestamp`

**Optional fields:** `talkgroup`, `frequency`, `source`, `systemLabel`, `talkgroupLabel`, `talkgroupGroup`, `talkgroupTag`, `talkerAlias`, `patches`, `audioPath`, `audioFilename`, `audioContentType`, `audioSize`, `uploadIp`, `testMode`

```json
{
  "apiKey": "your-api-key",
  "systemId": "sys001",
  "timestamp": 1700000000,
  "talkgroup": 100,
  "frequency": 851000000,
  "systemLabel": "County Fire",
  "talkgroupLabel": "Dispatch"
}
```

Response:
```json
{
  "status": "ok",
  "message": "Call processed successfully",
  "callId": "123"
}
```

### `GET /stats`
Returns call statistics from the `system_stats` and `talkgroup_stats` views.

### `GET /api/calls/recent?limit=50&offset=0`
Returns recent radio calls ordered by ID descending.

## GraphQL API

The GraphQL gateway (port 8005) queries PostgreSQL directly and provides:

- `recentCalls(limit, offset)` - Paginated call list
- `call(id)` - Single call by ID
- `statistics` - Aggregate stats with per-system and per-talkgroup breakdowns
- `systems` - All system info from `system_stats`
- `talkgroups(systemId)` - Talkgroups for a given system
- `health` - Gateway health status

Visit `http://localhost:8005/playground` for an interactive query editor.

## Project Structure

```
.
├── gateway/                    # Proxygen HTTP gateway (C++)
├── implementations/
│   ├── go/                     # Go backend (Ent ORM, port 8001)
│   ├── cpp/                    # C++ backend (libpq, port 8002)
│   ├── python/                 # Python backend (FastAPI, port 8003)
│   └── rust/                   # Rust backend (Axum, port 8004)
├── graphql/                    # GraphQL gateway (Go, port 8005)
├── dashboard/                  # React dashboard (port 3000)
├── schema/
│   └── database.sql            # PostgreSQL schema with triggers
├── thrift/
│   └── radio.thrift            # Shared Thrift IDL
├── tests/
│   └── integration/            # Cross-backend integration tests
├── docker-compose.yml
└── BUCK                        # Root Buck2 config
```

## Database

All backends share the same PostgreSQL schema. Key tables:

- `radio_calls` - Main call storage
- `system_stats` - Per-system aggregates (maintained by DB trigger)
- `talkgroup_stats` - Per-talkgroup aggregates (maintained by DB trigger)
- `api_keys` - API key authentication

Statistics are updated automatically by the `update_call_statistics()` trigger on INSERT to `radio_calls`. Backends must not manually update stats tables.

## Build System

The project uses Buck2 as its primary build system:

```bash
buck2 build //implementations/go:server
buck2 build //implementations/cpp:server
buck2 build //implementations/python:server
buck2 build //implementations/rust:server
buck2 build //graphql:server
```

## Integration Tests

```bash
./tests/integration/test_all_backends.sh
```

Tests all backend health endpoints, processes identical calls through each backend, verifies stats consistency, and checks GraphQL gateway reads.

## Ports

| Service           | Port |
|-------------------|------|
| Go Backend        | 8001 |
| C++ Backend       | 8002 |
| Python Backend    | 8003 |
| Rust Backend      | 8004 |
| GraphQL Gateway   | 8005 |
| React Dashboard   | 3000 |
| PostgreSQL        | 5432 (Docker) / 5433 (local) |

## Implementation Details

### Go
Native HTTP server with [Ent](https://entgo.io/) ORM for database operations. Generated entity code in `ent/` directory.

### C++
Proxygen-based HTTP server with raw `libpq` for PostgreSQL. Uses fbthrift-generated types.

### Python
[FastAPI](https://fastapi.tiangolo.com/) with `psycopg2` connection pooling. Pydantic models for request validation.

### Rust
[Axum](https://github.com/tokio-rs/axum) async HTTP server with `deadpool-postgres` connection pooling.

### GraphQL Gateway
Go server using [`graphql-go/graphql`](https://github.com/graphql-go/graphql) with programmatic schema definition. Queries PostgreSQL directly via `lib/pq`.

### React Dashboard
Vite + React 18 + TypeScript with Apollo Client polling the GraphQL gateway every 5 seconds.
