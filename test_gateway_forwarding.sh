#!/bin/bash

echo "=== Testing Gateway to Backend Forwarding ==="
echo

# Create a multipart form data file for testing
BOUNDARY="----WebKitFormBoundary7MA4YWxkTrZu0gW"
TEMP_FILE="/tmp/test_upload.txt"

cat > $TEMP_FILE << EOF
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="key"

test-api-key-12345
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="system"

123456
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="dateTime"

1759000000
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="talkgroup"

54321
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="frequency"

859012500
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="talkgroupLabel"

Fire Dispatch
------WebKitFormBoundary7MA4YWxkTrZu0gW
Content-Disposition: form-data; name="audio"; filename="test.mp3"
Content-Type: audio/mpeg

[binary audio data would go here]
------WebKitFormBoundary7MA4YWxkTrZu0gW--
EOF

echo "1. First check if the gateway is running..."
curl -s http://localhost:8080/health | python3 -c "
import sys, json
try:
    data = json.load(sys.stdin)
    print(f'  Gateway health: {data.get(\"status\", \"unknown\")}')
except:
    print('  Gateway not responding on port 8080')
"
echo

echo "2. Testing upload to gateway (should forward to backend)..."
curl -X POST http://localhost:8080/api/call-upload \
  -H "Content-Type: multipart/form-data; boundary=$BOUNDARY" \
  --data-binary "@$TEMP_FILE" \
  -s -v 2>&1 | grep -E "(< HTTP|Call imported|error|failed)" | sed 's/^/  /'
echo

echo "3. Check if Go backend received the call..."
sleep 1
curl -s http://localhost:8001/stats | python3 -c "
import sys, json
try:
    data = json.load(sys.stdin)
    print(f'  Total calls in backend: {data.get(\"totalCalls\", 0)}')
except Exception as e:
    print(f'  Error getting stats: {e}')
"
echo

# Clean up
rm -f $TEMP_FILE

echo "=== Gateway Forwarding Test Complete ==="