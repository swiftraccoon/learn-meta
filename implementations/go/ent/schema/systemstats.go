package schema

import (
	"time"

	"entgo.io/contrib/entgql"
	"entgo.io/ent"
	"entgo.io/ent/schema"
	"entgo.io/ent/schema/field"
	"entgo.io/ent/schema/index"
)

// SystemStats holds the schema definition for the SystemStats entity.
type SystemStats struct {
	ent.Schema
}

// Fields of the SystemStats.
func (SystemStats) Fields() []ent.Field {
	return []ent.Field{
		field.Int("id").
			StorageKey("id"),
		field.String("system_id").
			NotEmpty().
			Unique(),
		field.String("system_label").
			Optional().
			Nillable(),
		field.Int64("total_calls").
			Default(0),
		field.Time("first_seen").
			Default(time.Now),
		field.Time("last_updated").
			Default(time.Now).
			StorageKey("last_updated"),
	}
}

// Edges of the SystemStats.
func (SystemStats) Edges() []ent.Edge {
	return nil
}

// Indexes of the SystemStats.
func (SystemStats) Indexes() []ent.Index {
	return []ent.Index{
		index.Fields("system_id").
			Unique(),
	}
}

// Annotations of the SystemStats.
func (SystemStats) Annotations() []schema.Annotation {
	return []schema.Annotation{
		entgql.QueryField(),
		entgql.Mutations(entgql.MutationCreate(), entgql.MutationUpdate()),
		schema.Comment("System-level statistics"),
	}
}