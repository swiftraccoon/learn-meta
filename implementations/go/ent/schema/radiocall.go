package schema

import (
	"time"

	"entgo.io/contrib/entgql"
	"entgo.io/ent"
	"entgo.io/ent/schema"
	"entgo.io/ent/schema/field"
	"entgo.io/ent/schema/index"
)

// RadioCall holds the schema definition for the RadioCall entity.
type RadioCall struct {
	ent.Schema
}

// Fields of the RadioCall.
func (RadioCall) Fields() []ent.Field {
	return []ent.Field{
		field.Int("id").
			StorageKey("id"),
		field.String("api_key").
			NotEmpty(),
		field.String("system_id").
			NotEmpty().
			Annotations(entgql.OrderField("SYSTEM")),
		field.Time("timestamp").
			Annotations(entgql.OrderField("TIMESTAMP")),
		field.Int("talkgroup").
			Optional().
			Nillable().
			Annotations(entgql.OrderField("TALKGROUP")),
		field.Int64("frequency").
			Optional().
			Nillable(),
		field.String("frequency_label").
			Optional().
			Nillable(),
		field.Int("source").
			Optional().
			Nillable(),
		field.String("system_label").
			Optional().
			Nillable(),
		field.String("talkgroup_label").
			Optional().
			Nillable(),
		field.String("talkgroup_group").
			Optional().
			Nillable(),
		field.String("talkgroup_tag").
			Optional().
			Nillable(),
		field.String("source_label").
			Optional().
			Nillable(),
		field.String("talker_alias").
			Optional().
			Nillable(),
		field.String("patches").
			Optional().
			Nillable(),
		field.String("audio_path").
			Optional().
			Nillable(),
		field.String("audio_filename").
			Optional().
			Nillable(),
		field.String("audio_content_type").
			Optional().
			Nillable(),
		field.Int("audio_size").
			Optional().
			Nillable(),
		field.JSON("metadata", map[string]interface{}{}).
			Optional(),
		field.Time("created_at").
			Default(time.Now).
			Immutable(),
		field.String("upload_ip").
			Optional().
			Nillable(),
		field.Time("upload_time").
			Optional().
			Nillable(),
		field.Bool("test_mode").
			Default(false),
		field.Bool("processed").
			Default(false),
		field.Time("processing_time").
			Optional().
			Nillable(),
		field.String("error_message").
			Optional().
			Nillable(),
	}
}

// Edges of the RadioCall.
func (RadioCall) Edges() []ent.Edge {
	return nil
}

// Indexes of the RadioCall.
func (RadioCall) Indexes() []ent.Index {
	return []ent.Index{
		index.Fields("timestamp"),
		index.Fields("system_id"),
		index.Fields("talkgroup"),
		index.Fields("source"),
		index.Fields("system_id", "timestamp", "talkgroup").
			Unique(),
	}
}

// Annotations of the RadioCall.
func (RadioCall) Annotations() []schema.Annotation {
	return []schema.Annotation{
		entgql.RelayConnection(),
		entgql.QueryField(),
		entgql.Mutations(entgql.MutationCreate()),
		schema.Comment("Radio call records from SDRTrunk"),
	}
}