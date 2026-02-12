package main

import (
	"encoding/json"
	"fmt"
	"log"
	"net/http"
	"os"
	"strconv"
	"time"

	"github.com/graphql-go/graphql"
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

	schema := buildSchema(db)

	mux := http.NewServeMux()

	mux.HandleFunc("/query", func(w http.ResponseWriter, r *http.Request) {
		if r.Method != http.MethodPost {
			http.Error(w, "Method not allowed", http.StatusMethodNotAllowed)
			return
		}

		var params struct {
			Query         string                 `json:"query"`
			OperationName string                 `json:"operationName"`
			Variables     map[string]interface{} `json:"variables"`
		}
		if err := json.NewDecoder(r.Body).Decode(&params); err != nil {
			w.Header().Set("Content-Type", "application/json")
			json.NewEncoder(w).Encode(map[string]interface{}{
				"errors": []map[string]string{{"message": "Invalid request body"}},
			})
			return
		}

		result := graphql.Do(graphql.Params{
			Schema:         schema,
			RequestString:  params.Query,
			VariableValues: params.Variables,
			OperationName:  params.OperationName,
		})

		w.Header().Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(result)
	})

	mux.HandleFunc("/playground", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/html")
		fmt.Fprint(w, playgroundHTML)
	})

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

func buildSchema(db *database.DB) graphql.Schema {
	radioCallType := graphql.NewObject(graphql.ObjectConfig{
		Name: "RadioCall",
		Fields: graphql.Fields{
			"id":               &graphql.Field{Type: graphql.NewNonNull(graphql.ID)},
			"apiKey":           &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"systemId":         &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"timestamp":        &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"talkgroup":        &graphql.Field{Type: graphql.Int},
			"frequency":        &graphql.Field{Type: graphql.Int},
			"source":           &graphql.Field{Type: graphql.Int},
			"systemLabel":      &graphql.Field{Type: graphql.String},
			"talkgroupLabel":   &graphql.Field{Type: graphql.String},
			"talkgroupGroup":   &graphql.Field{Type: graphql.String},
			"talkgroupTag":     &graphql.Field{Type: graphql.String},
			"talkerAlias":      &graphql.Field{Type: graphql.String},
			"patches":          &graphql.Field{Type: graphql.String},
			"audioPath":        &graphql.Field{Type: graphql.String},
			"audioFilename":    &graphql.Field{Type: graphql.String},
			"audioContentType": &graphql.Field{Type: graphql.String},
			"audioSize":        &graphql.Field{Type: graphql.Int},
			"uploadIp":         &graphql.Field{Type: graphql.String},
			"testMode":         &graphql.Field{Type: graphql.Boolean},
			"createdAt":        &graphql.Field{Type: graphql.String},
		},
	})

	systemCallCountType := graphql.NewObject(graphql.ObjectConfig{
		Name: "SystemCallCount",
		Fields: graphql.Fields{
			"systemId":   &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"label":      &graphql.Field{Type: graphql.String},
			"totalCalls": &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
		},
	})

	talkgroupCallCountType := graphql.NewObject(graphql.ObjectConfig{
		Name: "TalkgroupCallCount",
		Fields: graphql.Fields{
			"systemId":   &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"talkgroup":  &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"label":      &graphql.Field{Type: graphql.String},
			"group":      &graphql.Field{Type: graphql.String},
			"totalCalls": &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
		},
	})

	callStatsType := graphql.NewObject(graphql.ObjectConfig{
		Name: "CallStats",
		Fields: graphql.Fields{
			"totalCalls":   &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"callsToday":   &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"callsThisHour": &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"systems":      &graphql.Field{Type: graphql.NewList(systemCallCountType)},
			"talkgroups":   &graphql.Field{Type: graphql.NewList(talkgroupCallCountType)},
		},
	})

	systemInfoType := graphql.NewObject(graphql.ObjectConfig{
		Name: "SystemInfo",
		Fields: graphql.Fields{
			"systemId":    &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"systemLabel": &graphql.Field{Type: graphql.String},
			"totalCalls":  &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"firstSeen":   &graphql.Field{Type: graphql.String},
			"lastUpdated": &graphql.Field{Type: graphql.String},
		},
	})

	talkgroupInfoType := graphql.NewObject(graphql.ObjectConfig{
		Name: "TalkgroupInfo",
		Fields: graphql.Fields{
			"systemId":       &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"talkgroup":      &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"talkgroupLabel": &graphql.Field{Type: graphql.String},
			"talkgroupGroup": &graphql.Field{Type: graphql.String},
			"totalCalls":     &graphql.Field{Type: graphql.NewNonNull(graphql.Int)},
			"firstSeen":      &graphql.Field{Type: graphql.String},
			"lastUpdated":    &graphql.Field{Type: graphql.String},
		},
	})

	healthStatusType := graphql.NewObject(graphql.ObjectConfig{
		Name: "HealthStatus",
		Fields: graphql.Fields{
			"status":         &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"databaseStatus": &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"timestamp":      &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
			"version":        &graphql.Field{Type: graphql.NewNonNull(graphql.String)},
		},
	})

	queryType := graphql.NewObject(graphql.ObjectConfig{
		Name: "Query",
		Fields: graphql.Fields{
			"recentCalls": &graphql.Field{
				Type: graphql.NewList(radioCallType),
				Args: graphql.FieldConfigArgument{
					"limit":  &graphql.ArgumentConfig{Type: graphql.Int, DefaultValue: 50},
					"offset": &graphql.ArgumentConfig{Type: graphql.Int, DefaultValue: 0},
				},
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					if db == nil {
						return nil, fmt.Errorf("database not connected")
					}
					limit, _ := p.Args["limit"].(int)
					offset, _ := p.Args["offset"].(int)
					return db.GetRecentCalls(limit, offset)
				},
			},
			"call": &graphql.Field{
				Type: radioCallType,
				Args: graphql.FieldConfigArgument{
					"id": &graphql.ArgumentConfig{Type: graphql.NewNonNull(graphql.ID)},
				},
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					if db == nil {
						return nil, fmt.Errorf("database not connected")
					}
					idStr, _ := p.Args["id"].(string)
					id, err := strconv.Atoi(idStr)
					if err != nil {
						return nil, fmt.Errorf("invalid call ID")
					}
					return db.GetCall(id)
				},
			},
			"statistics": &graphql.Field{
				Type: callStatsType,
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					if db == nil {
						return nil, fmt.Errorf("database not connected")
					}
					stats, err := db.GetStatistics()
					if err != nil {
						return nil, err
					}
					systems, err := db.GetSystems()
					if err != nil {
						return nil, err
					}

					var sysList []map[string]interface{}
					for _, s := range systems {
						m := map[string]interface{}{
							"systemId":   s.SystemID,
							"totalCalls": s.TotalCalls,
						}
						if s.SystemLabel.Valid {
							m["label"] = s.SystemLabel.String
						}
						sysList = append(sysList, m)
					}

					tgs, err := db.GetAllTalkgroups()
					if err != nil {
						return nil, err
					}
					var tgList []map[string]interface{}
					for _, t := range tgs {
						m := map[string]interface{}{
							"systemId":   t.SystemID,
							"talkgroup":  t.Talkgroup,
							"totalCalls": t.TotalCalls,
						}
						if t.TalkgroupLabel.Valid {
							m["label"] = t.TalkgroupLabel.String
						}
						if t.TalkgroupGroup.Valid {
							m["group"] = t.TalkgroupGroup.String
						}
						tgList = append(tgList, m)
					}

					return map[string]interface{}{
						"totalCalls":   stats.TotalCalls,
						"callsToday":   stats.CallsToday,
						"callsThisHour": stats.CallsThisHour,
						"systems":      sysList,
						"talkgroups":   tgList,
					}, nil
				},
			},
			"systems": &graphql.Field{
				Type: graphql.NewList(systemInfoType),
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					if db == nil {
						return nil, fmt.Errorf("database not connected")
					}
					systems, err := db.GetSystems()
					if err != nil {
						return nil, err
					}
					var result []map[string]interface{}
					for _, s := range systems {
						m := map[string]interface{}{
							"systemId":   s.SystemID,
							"totalCalls": s.TotalCalls,
						}
						if s.SystemLabel.Valid {
							m["systemLabel"] = s.SystemLabel.String
						}
						if s.FirstSeen.Valid {
							m["firstSeen"] = s.FirstSeen.String
						}
						if s.LastUpdated.Valid {
							m["lastUpdated"] = s.LastUpdated.String
						}
						result = append(result, m)
					}
					return result, nil
				},
			},
			"talkgroups": &graphql.Field{
				Type: graphql.NewList(talkgroupInfoType),
				Args: graphql.FieldConfigArgument{
					"systemId": &graphql.ArgumentConfig{Type: graphql.NewNonNull(graphql.String)},
				},
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					if db == nil {
						return nil, fmt.Errorf("database not connected")
					}
					systemID, _ := p.Args["systemId"].(string)
					tgs, err := db.GetTalkgroups(systemID)
					if err != nil {
						return nil, err
					}
					var result []map[string]interface{}
					for _, t := range tgs {
						m := map[string]interface{}{
							"systemId":   t.SystemID,
							"talkgroup":  t.Talkgroup,
							"totalCalls": t.TotalCalls,
						}
						if t.TalkgroupLabel.Valid {
							m["talkgroupLabel"] = t.TalkgroupLabel.String
						}
						if t.TalkgroupGroup.Valid {
							m["talkgroupGroup"] = t.TalkgroupGroup.String
						}
						if t.FirstSeen.Valid {
							m["firstSeen"] = t.FirstSeen.String
						}
						if t.LastUpdated.Valid {
							m["lastUpdated"] = t.LastUpdated.String
						}
						result = append(result, m)
					}
					return result, nil
				},
			},
			"health": &graphql.Field{
				Type: healthStatusType,
				Resolve: func(p graphql.ResolveParams) (interface{}, error) {
					status := "degraded"
					dbStatus := "disconnected"
					if db != nil && db.IsConnected() {
						status = "healthy"
						dbStatus = "connected"
					}
					return map[string]interface{}{
						"status":         status,
						"databaseStatus": dbStatus,
						"timestamp":      time.Now().Format(time.RFC3339),
						"version":        "1.0.0",
					}, nil
				},
			},
		},
	})

	schema, err := graphql.NewSchema(graphql.SchemaConfig{
		Query: queryType,
	})
	if err != nil {
		log.Fatalf("Failed to create GraphQL schema: %v", err)
	}
	return schema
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
