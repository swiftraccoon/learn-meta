FROM rust:1.77-slim AS builder

RUN apt-get update && apt-get install -y pkg-config libssl-dev && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY Cargo.toml ./
COPY src/ ./src/

RUN cargo build --release

FROM debian:bookworm-slim

RUN apt-get update && apt-get install -y libssl3 ca-certificates && rm -rf /var/lib/apt/lists/*

COPY --from=builder /app/target/release/radio-rust /usr/local/bin/radio-rust

ENV SERVER_PORT=8004
ENV DB_HOST=postgres
ENV DB_PORT=5432

EXPOSE 8004

CMD ["radio-rust"]
