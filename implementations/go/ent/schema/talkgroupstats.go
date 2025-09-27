package schema

import (
	"time"

	"entgo.io/contrib/entgql"
	"entgo.io/ent"
	"entgo.io/ent/schema"
	"entgo.io/ent/schema/field"
	"entgo.io/ent/schema/index"
)

// TalkgroupStats holds the schema definition for the TalkgroupStats entity.
type TalkgroupStats struct {
	ent.Schema
}

// Fields of the TalkgroupStats.
func (TalkgroupStats) Fields() []ent.Field {
	return []ent.Field{
		field.Int("id").
			StorageKey("id"),
		field.String("system_id").
			NotEmpty(),
		field.Int("talkgroup").
			Positive(),
		field.String("talkgroup_label").
			Optional().
			Nillable(),
		field.String("talkgroup_group").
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

// Edges of the TalkgroupStats.
func (TalkgroupStats) Edges() []ent.Edge {
	return nil
}

// Indexes of the TalkgroupStats.
func (TalkgroupStats) Indexes() []ent.Index {
	return []ent.Index{
		index.Fields("system_id", "talkgroup").
			Unique(),
		index.Fields("system_id"),
		index.Fields("talkgroup"),
	}
}

// Annotations of the TalkgroupStats.
func (TalkgroupStats) Annotations() []schema.Annotation {
	return []schema.Annotation{
		entgql.QueryField(),
		entgql.Mutations(entgql.MutationCreate(), entgql.MutationUpdate()),
		schema.Comment("Talkgroup-level statistics"),
	}
}