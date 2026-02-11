#!/bin/bash
# Integration test script for all backend implementations
# Tests health, process, stats, and recent_calls endpoints
# Verifies consistent behavior across Go, Python, and Rust backends

set -e

PASS=0
FAIL=0
TOTAL=0

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

assert_eq() {
    TOTAL=$((TOTAL + 1))
    if [ "$1" = "$2" ]; then
        PASS=$((PASS + 1))
        echo -e "  ${GREEN}PASS${NC}: $3"
    else
        FAIL=$((FAIL + 1))
        echo -e "  ${RED}FAIL${NC}: $3 (expected '$1', got '$2')"
    fi
}

assert_contains() {
    TOTAL=$((TOTAL + 1))
    if echo "$1" | grep -q "$2"; then
        PASS=$((PASS + 1))
        echo -e "  ${GREEN}PASS${NC}: $3"
    else
        FAIL=$((FAIL + 1))
        echo -e "  ${RED}FAIL${NC}: $3 (expected to contain '$2')"
    fi
}

# Backend ports
GO_PORT=${GO_PORT:-8001}
PYTHON_PORT=${PYTHON_PORT:-8003}
RUST_PORT=${RUST_PORT:-8004}
GRAPHQL_PORT=${GRAPHQL_PORT:-8005}

BACKENDS=("go:$GO_PORT" "python:$PYTHON_PORT" "rust:$RUST_PORT")

echo -e "${YELLOW}=== SDRTrunk API Integration Tests ===${NC}"
echo ""

# Test 1: Health endpoints
echo -e "${YELLOW}--- Health Checks ---${NC}"
for backend in "${BACKENDS[@]}"; do
    name="${backend%%:*}"
    port="${backend##*:}"

    response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$port/health" 2>/dev/null || echo "000")
    if [ "$response" = "200" ]; then
        assert_eq "200" "$response" "$name health check returns 200"

        body=$(curl -s "http://localhost:$port/health" 2>/dev/null)
        assert_contains "$body" "healthy" "$name health status is healthy"
    else
        echo -e "  ${YELLOW}SKIP${NC}: $name backend not running on port $port"
    fi
done

echo ""

# Test 2: Process call (POST /api/process)
echo -e "${YELLOW}--- Process Call ---${NC}"
TIMESTAMP=$(date +%s)

for backend in "${BACKENDS[@]}"; do
    name="${backend%%:*}"
    port="${backend##*:}"

    response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$port/health" 2>/dev/null || echo "000")
    if [ "$response" != "200" ]; then
        echo -e "  ${YELLOW}SKIP${NC}: $name backend not running"
        continue
    fi

    # Use unique timestamp per backend to avoid duplicate rejection
    TS=$((TIMESTAMP + RANDOM))

    result=$(curl -s -X POST "http://localhost:$port/api/process" \
        -H "Content-Type: application/json" \
        -d "{
            \"apiKey\": \"test-api-key-12345\",
            \"systemId\": \"test-system\",
            \"timestamp\": $TS,
            \"talkgroup\": 100,
            \"frequency\": 851000000,
            \"source\": 42,
            \"systemLabel\": \"Test System\",
            \"talkgroupLabel\": \"Fire Dispatch\",
            \"talkgroupGroup\": \"Fire\",
            \"talkgroupTag\": \"Dispatch\",
            \"testMode\": true
        }" 2>/dev/null)

    assert_contains "$result" '"status":"ok"' "$name process call returns ok status"
    assert_contains "$result" '"callId"' "$name process call returns callId"
done

echo ""

# Test 3: Stats endpoint
echo -e "${YELLOW}--- Statistics ---${NC}"
for backend in "${BACKENDS[@]}"; do
    name="${backend%%:*}"
    port="${backend##*:}"

    response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$port/health" 2>/dev/null || echo "000")
    if [ "$response" != "200" ]; then
        echo -e "  ${YELLOW}SKIP${NC}: $name backend not running"
        continue
    fi

    stats=$(curl -s "http://localhost:$port/stats" 2>/dev/null)
    assert_contains "$stats" '"totalCalls"' "$name stats returns totalCalls"
    assert_contains "$stats" '"callsToday"' "$name stats returns callsToday"
done

echo ""

# Test 4: Recent calls endpoint
echo -e "${YELLOW}--- Recent Calls ---${NC}"
for backend in "${BACKENDS[@]}"; do
    name="${backend%%:*}"
    port="${backend##*:}"

    response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$port/health" 2>/dev/null || echo "000")
    if [ "$response" != "200" ]; then
        echo -e "  ${YELLOW}SKIP${NC}: $name backend not running"
        continue
    fi

    calls=$(curl -s "http://localhost:$port/api/calls/recent?limit=5" 2>/dev/null)
    assert_contains "$calls" '"calls"' "$name recent calls returns calls array"
done

echo ""

# Test 5: GraphQL gateway
echo -e "${YELLOW}--- GraphQL Gateway ---${NC}"
gql_response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$GRAPHQL_PORT/health" 2>/dev/null || echo "000")
if [ "$gql_response" = "200" ]; then
    assert_eq "200" "$gql_response" "GraphQL gateway health returns 200"

    stats_result=$(curl -s -X POST "http://localhost:$GRAPHQL_PORT/query" \
        -H "Content-Type: application/json" \
        -d '{"query":"{ statistics { totalCalls callsToday } }"}' 2>/dev/null)

    assert_contains "$stats_result" '"totalCalls"' "GraphQL statistics query works"
else
    echo -e "  ${YELLOW}SKIP${NC}: GraphQL gateway not running on port $GRAPHQL_PORT"
fi

echo ""

# Test 6: Duplicate rejection
echo -e "${YELLOW}--- Duplicate Rejection ---${NC}"
DUP_TS=$((TIMESTAMP + 99999))
for backend in "${BACKENDS[@]}"; do
    name="${backend%%:*}"
    port="${backend##*:}"

    response=$(curl -s -o /dev/null -w "%{http_code}" "http://localhost:$port/health" 2>/dev/null || echo "000")
    if [ "$response" != "200" ]; then
        echo -e "  ${YELLOW}SKIP${NC}: $name backend not running"
        continue
    fi

    # First insert
    curl -s -X POST "http://localhost:$port/api/process" \
        -H "Content-Type: application/json" \
        -d "{
            \"apiKey\": \"test-api-key-12345\",
            \"systemId\": \"dup-test\",
            \"timestamp\": $DUP_TS,
            \"talkgroup\": 999
        }" > /dev/null 2>&1

    # Duplicate insert
    dup_result=$(curl -s -X POST "http://localhost:$port/api/process" \
        -H "Content-Type: application/json" \
        -d "{
            \"apiKey\": \"test-api-key-12345\",
            \"systemId\": \"dup-test\",
            \"timestamp\": $DUP_TS,
            \"talkgroup\": 999
        }" 2>/dev/null)

    assert_contains "$dup_result" "duplicate" "$name rejects duplicate calls"
done

echo ""

# Summary
echo -e "${YELLOW}=== Results ===${NC}"
echo -e "Total: $TOTAL | ${GREEN}Pass: $PASS${NC} | ${RED}Fail: $FAIL${NC}"

if [ $FAIL -gt 0 ]; then
    exit 1
fi
