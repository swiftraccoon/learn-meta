FROM golang:1.24-alpine AS builder

WORKDIR /app
COPY go.mod go.sum ./
RUN go mod download

COPY . .
RUN CGO_ENABLED=0 go build -o radio-go ./cmd/server

FROM alpine:3.19

RUN apk add --no-cache ca-certificates

COPY --from=builder /app/radio-go /usr/local/bin/radio-go

ENV SERVER_PORT=8001
ENV DATABASE_URL=postgres://postgres:password@postgres:5432/sdrtrunk?sslmode=disable

EXPOSE 8001

CMD ["radio-go"]
