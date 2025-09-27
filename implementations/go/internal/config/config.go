package config

import (
	"os"
	"strconv"
)

// Config holds the application configuration
type Config struct {
	ServerPort      string
	DatabaseURL     string
	EnableGraphQL   bool
	GraphQLPath     string
	HealthCheckPath string
	ProcessPath     string
	StatsPath       string
}

// Load loads configuration from environment variables with defaults
func Load() *Config {
	return &Config{
		ServerPort:      getEnv("SERVER_PORT", "8001"),
		DatabaseURL:     getEnv("DATABASE_URL", "postgres://postgres:password@localhost:5433/sdrtrunk?sslmode=disable"),
		EnableGraphQL:   getEnvBool("ENABLE_GRAPHQL", true),
		GraphQLPath:     getEnv("GRAPHQL_PATH", "/graphql"),
		HealthCheckPath: getEnv("HEALTH_PATH", "/health"),
		ProcessPath:     getEnv("PROCESS_PATH", "/process-call"),
		StatsPath:       getEnv("STATS_PATH", "/stats"),
	}
}

// getEnv gets an environment variable with a fallback
func getEnv(key, fallback string) string {
	if value := os.Getenv(key); value != "" {
		return value
	}
	return fallback
}

// getEnvBool gets a boolean environment variable with a fallback
func getEnvBool(key string, fallback bool) bool {
	if value := os.Getenv(key); value != "" {
		parsed, err := strconv.ParseBool(value)
		if err == nil {
			return parsed
		}
	}
	return fallback
}