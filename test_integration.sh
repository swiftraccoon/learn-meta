#!/bin/bash

echo "=== Phase 2 Integration Test ==="
echo

# Test 1: Go backend health check
echo "1. Testing Go backend health check..."
curl -s http://localhost:8001/health | python3 -c "
import sys, json
data = json.load(sys.stdin)
print(f\"  Status: {data['status']}\")
print(f\"  Database: {data['databaseStatus']}\")
"
echo

# Test 2: Direct call to Go backend process endpoint
echo "2. Testing direct call to Go backend /process-call..."
curl -X POST http://localhost:8001/process-call \
  -H "Content-Type: application/json" \
  -d '{
    "apiKey": "test-key-direct",
    "systemId": "test123",
    "timestamp": 1759000000,
    "talkgroup": 12345,
    "frequency": 859012500,
    "systemLabel": "Test System",
    "testMode": false
  }' -s | python3 -c "
import sys, json
try:
    data = json.load(sys.stdin)
    print(f\"  Status: {data.get('status', 'unknown')}\")
    print(f\"  Message: {data.get('message', 'none')}\")
    if 'callId' in data:
        print(f\"  Call ID: {data['callId']}\")
except:
    print(f\"  Raw response: {sys.stdin.read()}\")
"
echo

# Test 3: Stats endpoint
echo "3. Testing Go backend stats endpoint..."
curl -s http://localhost:8001/stats | python3 -c "
import sys, json
try:
    data = json.load(sys.stdin)
    if 'error' in data:
        print(f\"  Error: {data['error']}\")
    else:
        print(f\"  Total calls: {data.get('totalCalls', 0)}\")
        print(f\"  Calls today: {data.get('callsToday', 0)}\")
except Exception as e:
    print(f\"  Failed to parse: {e}\")
"
echo

# Test 4: GraphQL endpoint
echo "4. Testing GraphQL endpoint..."
curl -s -X POST http://localhost:8001/graphql \
  -H "Content-Type: application/json" \
  -d '{"query": "{ __typename }"}' | python3 -c "
import sys, json
try:
    data = json.load(sys.stdin)
    print(f\"  GraphQL data: {data.get('data', {})}\")
except:
    print(\"  GraphQL not fully configured (expected)\")
"
echo

echo "=== Integration Test Complete ==="#