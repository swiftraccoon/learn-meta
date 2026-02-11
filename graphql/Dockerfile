FROM golang:1.22-alpine AS builder

WORKDIR /app
COPY go.mod go.sum ./
RUN go mod download

COPY . .
RUN CGO_ENABLED=0 go build -o graphql-server server.go

FROM alpine:3.19

RUN apk add --no-cache ca-certificates

COPY --from=builder /app/graphql-server /usr/local/bin/graphql-server

ENV SERVER_PORT=8005
ENV DB_HOST=postgres
ENV DB_PORT=5432

EXPOSE 8005

CMD ["graphql-server"]
