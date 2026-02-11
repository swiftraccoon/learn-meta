package main

import (
	"encoding/json"
	"fmt"
	"log"
	"net/http"
	"os"
	"regexp"
	"strconv"
	"strings"

	"github.com/learn-meta/graphql-gateway/graph"
	"github.com/learn-meta/graphql-gateway/internal/database"
	"github.com/rs/cors"
)

func main() {
	port := getEnv("SERVER_PORT", "8005")

	db, err := database.New()
	if err != nil {
		log.Printf("Warning: Failed to connect to database: %v", err)
		log.Println("Running in degraded mode without database")
	} else {
		defer db.Close()
		log.Println("Connected to PostgreSQL database")
	}

	resolver := &graph.Resolver{DB: db}

	mux := http.NewServeMux()

	// GraphQL endpoint
	mux.HandleFunc("/query", func(w http.ResponseWriter, r *http.Request) {
		handleGraphQL(w, r, resolver)
	})

	// Playground
	mux.HandleFunc("/playground", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/html")
		fmt.Fprint(w, playgroundHTML)
	})

	// Health
	mux.HandleFunc("/health", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(map[string]string{
			"status":  "healthy",
			"service": "graphql-gateway",
		})
	})

	handler := cors.New(cors.Options{
		AllowedOrigins:   []string{"*"},
		AllowedMethods:   []string{"GET", "POST", "OPTIONS"},
		AllowedHeaders:   []string{"Content-Type", "Authorization"},
		AllowCredentials: true,
	}).Handler(mux)

	log.Printf("Starting GraphQL gateway on port %s", port)
	log.Printf("GraphQL endpoint: http://localhost:%s/query", port)
	log.Printf("Playground: http://localhost:%s/playground", port)

	if err := http.ListenAndServe(":"+port, handler); err != nil {
		log.Fatalf("Failed to start server: %v", err)
	}
}

type graphQLRequest struct {
	Query         string                 `json:"query"`
	OperationName string                 `json:"operationName"`
	Variables     map[string]interface{} `json:"variables"`
}

func handleGraphQL(w http.ResponseWriter, r *http.Request, resolver *graph.Resolver) {
	if r.Method != http.MethodPost {
		http.Error(w, "Method not allowed", http.StatusMethodNotAllowed)
		return
	}

	var req graphQLRequest
	if err := json.NewDecoder(r.Body).Decode(&req); err != nil {
		writeGraphQLError(w, "Invalid request body")
		return
	}

	ctx := r.Context()
	qr := resolver.Query()

	// Simple query dispatcher - parses common GraphQL query patterns
	result, err := dispatchQuery(ctx, qr, req.Query, req.Variables)
	if err != nil {
		writeGraphQLError(w, err.Error())
		return
	}

	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(map[string]interface{}{
		"data": result,
	})
}

func dispatchQuery(ctx interface{}, qr graph.QueryResolver, query string, variables map[string]interface{}) (map[string]interface{}, error) {
	// Use context.Context
	c := ctx.(interface{ Done() <-chan struct{} })
	_ = c

	result := make(map[string]interface{})
	query = strings.TrimSpace(query)

	// Parse top-level fields from the query
	// Match patterns like: recentCalls(limit: 5) { ... }
	// or: statistics { ... }
	recentCallsRe := regexp.MustCompile(`recentCalls\s*(?:\(\s*limit:\s*(\d+)(?:\s*,\s*offset:\s*(\d+))?\s*\))?`)
	if m := recentCallsRe.FindStringSubmatch(query); m != nil {
		limit := 50
		offset := 0
		if m[1] != "" {
			limit, _ = strconv.Atoi(m[1])
		}
		if m[2] != "" {
			offset, _ = strconv.Atoi(m[2])
		}
		calls, err := qr.RecentCalls(nil, &limit, &offset)
		if err != nil {
			return nil, err
		}
		result["recentCalls"] = calls
	}

	callRe := regexp.MustCompile(`\bcall\s*\(\s*id:\s*"?(\d+)"?\s*\)`)
	if m := callRe.FindStringSubmatch(query); m != nil {
		call, err := qr.Call(nil, m[1])
		if err != nil {
			return nil, err
		}
		result["call"] = call
	}

	if strings.Contains(query, "statistics") {
		stats, err := qr.Statistics(nil)
		if err != nil {
			return nil, err
		}
		result["statistics"] = stats
	}

	if strings.Contains(query, "systems") && !strings.Contains(query, "talkgroups") {
		systems, err := qr.Systems(nil)
		if err != nil {
			return nil, err
		}
		result["systems"] = systems
	}

	talkgroupsRe := regexp.MustCompile(`talkgroups\s*\(\s*systemId:\s*"([^"]+)"\s*\)`)
	if m := talkgroupsRe.FindStringSubmatch(query); m != nil {
		tgs, err := qr.Talkgroups(nil, m[1])
		if err != nil {
			return nil, err
		}
		result["talkgroups"] = tgs
	}

	if strings.Contains(query, "health") {
		health, err := qr.Health(nil)
		if err != nil {
			return nil, err
		}
		result["health"] = health
	}

	if len(result) == 0 {
		return nil, fmt.Errorf("no recognized query fields found")
	}

	return result, nil
}

func writeGraphQLError(w http.ResponseWriter, msg string) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(http.StatusOK) // GraphQL returns 200 even on errors
	json.NewEncoder(w).Encode(map[string]interface{}{
		"data":   nil,
		"errors": []map[string]string{{"message": msg}},
	})
}

const playgroundHTML = `<!DOCTYPE html>
<html>
<head>
  <title>GraphQL Playground - SDRTrunk API</title>
  <style>
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif; background: #0d1117; color: #c9d1d9; }
    .container { max-width: 1000px; margin: 0 auto; padding: 20px; }
    h1 { color: #58a6ff; margin-bottom: 20px; }
    textarea { width: 100%; height: 200px; background: #161b22; border: 1px solid #30363d; color: #c9d1d9; font-family: 'SF Mono', monospace; padding: 12px; border-radius: 6px; resize: vertical; font-size: 14px; }
    button { background: #238636; color: white; border: none; padding: 10px 24px; border-radius: 6px; cursor: pointer; font-size: 14px; margin: 10px 0; }
    button:hover { background: #2ea043; }
    pre { background: #161b22; border: 1px solid #30363d; padding: 12px; border-radius: 6px; overflow-x: auto; margin-top: 10px; font-size: 13px; }
    .examples { margin: 20px 0; }
    .example-btn { background: #21262d; border: 1px solid #30363d; color: #c9d1d9; padding: 6px 12px; border-radius: 6px; cursor: pointer; margin: 4px; font-size: 12px; }
    .example-btn:hover { background: #30363d; }
  </style>
</head>
<body>
  <div class="container">
    <h1>GraphQL Playground</h1>
    <div class="examples">
      <span style="color:#8b949e">Examples:</span>
      <button class="example-btn" onclick="setQuery('{ statistics { totalCalls callsToday callsThisHour } }')">Statistics</button>
      <button class="example-btn" onclick="setQuery('{ recentCalls(limit: 5) { id systemId talkgroupLabel timestamp } }')">Recent Calls</button>
      <button class="example-btn" onclick="setQuery('{ systems { systemId systemLabel totalCalls } }')">Systems</button>
      <button class="example-btn" onclick="setQuery('{ health { status databaseStatus timestamp } }')">Health</button>
    </div>
    <textarea id="query">{ statistics { totalCalls callsToday callsThisHour } }</textarea>
    <br>
    <button onclick="runQuery()">Run Query</button>
    <h3 style="margin-top:20px; color:#8b949e">Response:</h3>
    <pre id="result">Click "Run Query" to execute</pre>
  </div>
  <script>
    function setQuery(q) { document.getElementById('query').value = q; }
    async function runQuery() {
      const query = document.getElementById('query').value;
      try {
        const res = await fetch('/query', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ query })
        });
        const data = await res.json();
        document.getElementById('result').textContent = JSON.stringify(data, null, 2);
      } catch (e) {
        document.getElementById('result').textContent = 'Error: ' + e.message;
      }
    }
  </script>
</body>
</html>`

func getEnv(key, fallback string) string {
	if val := os.Getenv(key); val != "" {
		return val
	}
	return fallback
}
