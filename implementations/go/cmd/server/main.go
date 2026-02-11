package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"fmt"
	"log"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"

	"entgo.io/ent/dialect"
	entsql "entgo.io/ent/dialect/sql"
	"github.com/gorilla/mux"
	_ "github.com/lib/pq"

	"github.com/learn-meta/radio-go/ent"
	"github.com/learn-meta/radio-go/internal/config"
	"github.com/learn-meta/radio-go/internal/handlers"
)

func main() {
	// Load configuration
	cfg := config.Load()

	// Setup logging
	log.SetPrefix("[GO-BACKEND] ")
	log.SetFlags(log.LstdFlags | log.Lshortfile)

	// Connect to database
	client, err := setupDatabase(cfg.DatabaseURL)
	if err != nil {
		log.Printf("Warning: Failed to connect to database: %v", err)
		log.Printf("Running in degraded mode without database")
		client = nil
	} else {
		defer client.Close()
		log.Printf("Successfully connected to database")

		// Run migrations (if needed)
		if err := client.Schema.Create(context.Background()); err != nil {
			log.Printf("Warning: Failed to create schema: %v", err)
		}
	}

	// Create router
	router := mux.NewRouter()

	// Setup handlers
	healthHandler := handlers.NewHealthHandler(client)
	router.Handle(cfg.HealthCheckPath, healthHandler).Methods("GET")

	// Always setup process handler (it will handle database errors gracefully)
	processHandler := handlers.NewProcessHandler(client)
	router.Handle(cfg.ProcessPath, processHandler).Methods("POST")

	// Always setup stats handler (it will handle database errors gracefully)
	statsHandler := handlers.NewStatsHandler(client)
	router.Handle(cfg.StatsPath, statsHandler).Methods("GET")

	// Recent calls handler
	recentCallsHandler := handlers.NewRecentCallsHandler(client)
	router.Handle("/api/calls/recent", recentCallsHandler).Methods("GET")

	// Setup GraphQL if enabled and database is available
	if cfg.EnableGraphQL && client != nil {
		setupGraphQL(router, client, cfg.GraphQLPath)
	}

	// Add logging middleware
	router.Use(loggingMiddleware)

	// Create HTTP server
	srv := &http.Server{
		Addr:         ":" + cfg.ServerPort,
		Handler:      router,
		ReadTimeout:  15 * time.Second,
		WriteTimeout: 15 * time.Second,
		IdleTimeout:  60 * time.Second,
	}

	// Start server in a goroutine
	go func() {
		log.Printf("Starting Go backend server on port %s", cfg.ServerPort)
		log.Printf("Health check: http://localhost:%s%s", cfg.ServerPort, cfg.HealthCheckPath)
		log.Printf("Process endpoint: http://localhost:%s%s", cfg.ServerPort, cfg.ProcessPath)
		log.Printf("Stats endpoint: http://localhost:%s%s", cfg.ServerPort, cfg.StatsPath)
		if cfg.EnableGraphQL && client != nil {
			log.Printf("GraphQL playground: http://localhost:%s%s", cfg.ServerPort, cfg.GraphQLPath)
		}

		if err := srv.ListenAndServe(); err != nil && err != http.ErrServerClosed {
			log.Fatalf("Failed to start server: %v", err)
		}
	}()

	// Wait for interrupt signal to gracefully shutdown the server
	quit := make(chan os.Signal, 1)
	signal.Notify(quit, syscall.SIGINT, syscall.SIGTERM)
	<-quit

	log.Println("Shutting down server...")

	// Graceful shutdown with timeout
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()

	if err := srv.Shutdown(ctx); err != nil {
		log.Printf("Server forced to shutdown: %v", err)
	}

	log.Println("Server shutdown complete")
}

// setupDatabase creates the database connection
func setupDatabase(databaseURL string) (*ent.Client, error) {
	db, err := sql.Open("postgres", databaseURL)
	if err != nil {
		return nil, fmt.Errorf("opening database: %w", err)
	}

	// Configure connection pool
	db.SetMaxOpenConns(25)
	db.SetMaxIdleConns(5)
	db.SetConnMaxLifetime(5 * time.Minute)

	// Test connection
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()

	if err := db.PingContext(ctx); err != nil {
		return nil, fmt.Errorf("pinging database: %w", err)
	}

	// Create Ent driver and client
	drv := entsql.OpenDB(dialect.Postgres, db)
	client := ent.NewClient(ent.Driver(drv))

	return client, nil
}

// setupGraphQL configures the GraphQL endpoint
func setupGraphQL(router *mux.Router, client *ent.Client, path string) {
	// Basic GraphQL handler - returns sample data for now
	// Full gqlgen integration requires more setup
	router.HandleFunc(path, func(w http.ResponseWriter, r *http.Request) {
		ctx := r.Context()

		// For GET requests, show GraphQL playground
		if r.Method == "GET" {
			playgroundHTML := `<!DOCTYPE html>
<html>
<head>
    <title>GraphQL Playground</title>
    <link rel="stylesheet" href="https://unpkg.com/graphiql/graphiql.min.css" />
</head>
<body style="margin: 0;">
    <div id="graphiql" style="height: 100vh;">GraphQL Playground - Connect Ent schema for full functionality</div>
</body>
</html>`
			w.Header().Set("Content-Type", "text/html")
			w.Write([]byte(playgroundHTML))
			return
		}

		// For POST requests, return sample GraphQL response
		// This demonstrates the structure, but needs gqlgen for real queries
		response := map[string]interface{}{
			"data": map[string]interface{}{
				"message": "GraphQL foundation ready - gqlgen integration pending",
				"status": "partial",
			},
		}

		// If client is available, add some real stats
		if client != nil {
			count, _ := client.RadioCall.Query().Count(ctx)
			response["data"].(map[string]interface{})["totalCalls"] = count
		}

		w.Header().Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(response)
	}).Methods("GET", "POST")

	log.Printf("GraphQL endpoint configured at %s (basic implementation)", path)
}

// loggingMiddleware logs all HTTP requests
func loggingMiddleware(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		start := time.Now()

		// Create a response writer wrapper to capture status code
		wrapped := &responseWriter{ResponseWriter: w, statusCode: http.StatusOK}

		// Call the next handler
		next.ServeHTTP(wrapped, r)

		// Log the request
		duration := time.Since(start)
		log.Printf("%s %s %d %v %s",
			r.Method,
			r.URL.Path,
			wrapped.statusCode,
			duration,
			r.RemoteAddr,
		)
	})
}

// responseWriter wraps http.ResponseWriter to capture status code
type responseWriter struct {
	http.ResponseWriter
	statusCode int
}

// WriteHeader captures the status code
func (rw *responseWriter) WriteHeader(code int) {
	rw.statusCode = code
	rw.ResponseWriter.WriteHeader(code)
}