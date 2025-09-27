#!/bin/bash

echo "=== Verifying Database Content ==="
echo

# Use Go to query the database
cat > /tmp/test_db.go << 'EOF'
package main

import (
    "database/sql"
    "fmt"
    "log"
    _ "github.com/lib/pq"
)

func main() {
    db, err := sql.Open("postgres", "postgres://postgres:password@localhost:5433/sdrtrunk?sslmode=disable")
    if err != nil {
        log.Fatal(err)
    }
    defer db.Close()

    // Query recent calls
    rows, err := db.Query(`
        SELECT id, system_id, talkgroup, timestamp, api_key
        FROM radio_calls
        ORDER BY id DESC
        LIMIT 5
    `)
    if err != nil {
        log.Fatal(err)
    }
    defer rows.Close()

    fmt.Println("Recent calls in database:")
    for rows.Next() {
        var id int
        var systemId, apiKey string
        var talkgroup sql.NullInt32
        var timestamp string
        err := rows.Scan(&id, &systemId, &talkgroup, &timestamp, &apiKey)
        if err != nil {
            log.Fatal(err)
        }
        fmt.Printf("  ID: %d | System: %s | TG: %d | Key: %.20s...\n",
            id, systemId, talkgroup.Int32, apiKey)
    }

    // Get total count
    var count int
    err = db.QueryRow("SELECT COUNT(*) FROM radio_calls").Scan(&count)
    if err == nil {
        fmt.Printf("\nTotal calls in database: %d\n", count)
    }
}
EOF

cd /tmp && go run test_db.go

rm -f /tmp/test_db.go

echo
echo "=== Database Verification Complete ==="#