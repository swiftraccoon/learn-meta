#!/bin/bash

# End-to-end test for SDRTrunk gateway
# This script starts the gateway, runs tests, and checks results

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${GREEN}=== SDRTrunk Gateway E2E Test ===${NC}"

# Check if PostgreSQL is running
echo -n "Checking PostgreSQL... "
if pg_isready -h localhost -p 5433 -q 2>/dev/null; then
    echo -e "${GREEN}✓${NC}"
else
    echo -e "${RED}✗${NC}"
    echo -e "${YELLOW}Please start PostgreSQL first:${NC}"
    echo "  podman run -d --name postgres -e POSTGRES_PASSWORD=password -e POSTGRES_DB=sdrtrunk -p 5433:5432 postgres:15"
    exit 1
fi

# Build the gateway
echo -n "Building gateway... "
if cd "$PROJECT_ROOT" && ./ref/buck2/target/release/buck2 build //:gateway >/dev/null 2>&1; then
    echo -e "${GREEN}✓${NC}"
else
    echo -e "${RED}✗${NC}"
    echo "Build failed. Run manually to see errors: buck2 build //:gateway"
    exit 1
fi

# Start the gateway in background
echo -n "Starting gateway... "
GATEWAY_PID=""
cd "$PROJECT_ROOT"
./buck-out/v2/gen/root/*/gateway/http_gateway &
GATEWAY_PID=$!
sleep 3

# Check if gateway started successfully
if kill -0 $GATEWAY_PID 2>/dev/null; then
    echo -e "${GREEN}✓${NC} (PID: $GATEWAY_PID)"
else
    echo -e "${RED}✗${NC}"
    echo "Gateway failed to start"
    exit 1
fi

# Function to cleanup on exit
cleanup() {
    if [ ! -z "$GATEWAY_PID" ]; then
        echo -e "\n${YELLOW}Stopping gateway...${NC}"
        kill $GATEWAY_PID 2>/dev/null || true
        wait $GATEWAY_PID 2>/dev/null || true
    fi
}
trap cleanup EXIT

# Run health check
echo -n "Health check... "
HEALTH_RESPONSE=$(curl -s http://localhost:8080/health)
if echo "$HEALTH_RESPONSE" | grep -q "healthy"; then
    echo -e "${GREEN}✓${NC}"
else
    echo -e "${RED}✗${NC}"
    echo "Health check failed: $HEALTH_RESPONSE"
    exit 1
fi

# Run Python simulator tests
echo -e "\n${YELLOW}Running SDRTrunk simulator tests...${NC}"
cd "$SCRIPT_DIR"
python3 sdrtrunk_simulator.py \
    --gateway-url http://localhost:8080 \
    --mode both \
    --num-calls 5 \
    --delay 1.0

# Check test results
if [ $? -eq 0 ]; then
    echo -e "\n${GREEN}✓ All tests passed!${NC}"
    EXIT_CODE=0
else
    echo -e "\n${RED}✗ Some tests failed${NC}"
    EXIT_CODE=1
fi

# Show some stats from the database
echo -e "\n${YELLOW}Database statistics:${NC}"
psql -h localhost -p 5433 -U postgres -d sdrtrunk -t -c "
    SELECT
        COUNT(*) as total_calls,
        COUNT(DISTINCT system_id) as systems,
        COUNT(DISTINCT talkgroup) as talkgroups
    FROM radio_calls;
" 2>/dev/null || echo "Could not fetch database stats"

# Show gateway logs summary
echo -e "\n${YELLOW}Gateway log summary:${NC}"
echo "Requests processed: $(grep -c "Call upload successful" /tmp/gateway.log 2>/dev/null || echo "0")"
echo "Errors: $(grep -c "ERROR" /tmp/gateway.log 2>/dev/null || echo "0")"

exit $EXIT_CODE