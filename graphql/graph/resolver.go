package graph

import (
	"github.com/learn-meta/graphql-gateway/internal/database"
)

type Resolver struct {
	DB *database.DB
}
