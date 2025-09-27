#!/usr/bin/env python3
"""
SDRTrunk upload simulator for testing the gateway
Simulates the behavior of SDRTrunk's HTTP upload feature
"""

import requests
import time
import json
import os
import wave
import struct
import random
import argparse
from datetime import datetime
from typing import Dict, Any, Optional


class SDRTrunkSimulator:
    def __init__(self, gateway_url: str, api_key: str):
        self.gateway_url = gateway_url
        self.api_key = api_key
        self.session = requests.Session()
        self.session.headers.update({
            'Authorization': f'Bearer {api_key}'
        })

    def generate_test_audio(self, duration_seconds: float = 5.0) -> bytes:
        """Generate a test WAV file in memory"""
        sample_rate = 8000  # SDRTrunk typically uses 8kHz for P25
        num_samples = int(sample_rate * duration_seconds)

        # Generate some noise with occasional tones
        samples = []
        for i in range(num_samples):
            # Mix of noise and sine wave
            noise = random.randint(-1000, 1000)
            tone = int(5000 * (0.5 + 0.5 * ((i // 1000) % 2)))  # Alternating tone
            sample = noise + tone
            # Clamp to 16-bit range
            sample = max(-32768, min(32767, sample))
            samples.append(struct.pack('<h', sample))

        # Create WAV header
        wav_header = struct.pack(
            '<4sI4s4sIHHIIHH4sI',
            b'RIFF',
            36 + len(samples) * 2,
            b'WAVE',
            b'fmt ',
            16,  # fmt chunk size
            1,   # PCM
            1,   # Mono
            sample_rate,
            sample_rate * 2,  # Byte rate
            2,   # Block align
            16,  # Bits per sample
            b'data',
            len(samples) * 2
        )

        return wav_header + b''.join(samples)

    def upload_call(self, call_data: Dict[str, Any]) -> requests.Response:
        """Upload a simulated radio call"""

        # Prepare multipart form data
        files = {}
        data = {}

        # Add audio if requested
        if call_data.get('include_audio', True):
            audio_data = self.generate_test_audio(
                call_data.get('audio_duration', 5.0)
            )
            files['audio'] = (
                f"call_{call_data.get('timestamp', int(time.time()))}.wav",
                audio_data,
                'audio/wav'
            )

        # Add metadata fields
        metadata_fields = [
            'system_id', 'timestamp', 'frequency', 'talkgroup',
            'source', 'system_label', 'talkgroup_label',
            'talkgroup_group', 'talkgroup_tag', 'talker_alias',
            'patches', 'frequencies', 'sources', 'metadata'
        ]

        for field in metadata_fields:
            if field in call_data:
                value = call_data[field]
                if isinstance(value, (dict, list)):
                    value = json.dumps(value)
                else:
                    value = str(value)
                data[field] = value

        # Send the request
        response = self.session.post(
            f"{self.gateway_url}/api/call-upload",
            files=files,
            data=data,
            timeout=30
        )

        return response

    def simulate_p25_system(self, num_calls: int = 10, delay_seconds: float = 2.0):
        """Simulate a P25 radio system uploading calls"""

        system_id = "P25_SYSTEM_001"
        talkgroups = [
            (100, "Dispatch", "Public Safety"),
            (200, "Fire TAC 1", "Fire"),
            (300, "Police TAC 2", "Police"),
            (400, "EMS", "Medical"),
            (500, "Public Works", "Utilities"),
        ]

        sources = [1001, 1002, 1003, 1004, 1005, 2001, 2002, 3001]

        print(f"Starting P25 system simulation with {num_calls} calls...")

        successful = 0
        failed = 0

        for i in range(num_calls):
            tg_info = random.choice(talkgroups)

            call_data = {
                'system_id': system_id,
                'timestamp': int(time.time()),
                'frequency': 851000000 + random.randint(0, 5000000),
                'talkgroup': tg_info[0],
                'source': random.choice(sources),
                'system_label': 'Test P25 System',
                'talkgroup_label': tg_info[1],
                'talkgroup_group': tg_info[2],
                'talker_alias': f"Unit {random.choice(sources)}",
                'include_audio': True,
                'audio_duration': random.uniform(2.0, 15.0),
                'metadata': {
                    'call_type': 'voice',
                    'emergency': random.random() < 0.1,
                    'encrypted': False,
                    'signal_quality': random.randint(60, 100)
                }
            }

            try:
                response = self.upload_call(call_data)

                if response.status_code == 200:
                    successful += 1
                    print(f"Call {i+1}/{num_calls}: SUCCESS - TG {tg_info[0]} ({tg_info[1]})")
                else:
                    failed += 1
                    print(f"Call {i+1}/{num_calls}: FAILED - Status {response.status_code}")

            except Exception as e:
                failed += 1
                print(f"Call {i+1}/{num_calls}: ERROR - {e}")

            if i < num_calls - 1:
                time.sleep(delay_seconds)

        print(f"\nSimulation complete: {successful} successful, {failed} failed")
        return successful, failed

    def test_edge_cases(self):
        """Test various edge cases and error conditions"""

        test_cases = [
            {
                'name': 'Empty upload',
                'data': {},
                'expected_status': [400, 200]  # May accept or reject
            },
            {
                'name': 'Very long metadata',
                'data': {
                    'system_id': 'TEST',
                    'metadata': json.dumps({'data': 'x' * 10000})
                },
                'expected_status': [200]
            },
            {
                'name': 'Special characters',
                'data': {
                    'system_id': 'TEST-!@#$%^&*()',
                    'talkgroup_label': '测试中文',
                    'talker_alias': 'Test\nNewline\tTab'
                },
                'expected_status': [200]
            },
            {
                'name': 'Duplicate timestamp',
                'data': {
                    'system_id': 'TEST',
                    'timestamp': '1234567890'
                },
                'expected_status': [200]
            }
        ]

        print("Testing edge cases...")

        for test_case in test_cases:
            try:
                response = self.upload_call(test_case['data'])
                status_ok = response.status_code in test_case['expected_status']

                print(f"Test '{test_case['name']}': "
                      f"{'PASS' if status_ok else 'FAIL'} "
                      f"(Status: {response.status_code})")

            except Exception as e:
                print(f"Test '{test_case['name']}': ERROR - {e}")


def main():
    parser = argparse.ArgumentParser(description='SDRTrunk Gateway Test Simulator')
    parser.add_argument('--gateway-url', default='http://localhost:8080',
                        help='Gateway URL')
    parser.add_argument('--api-key',
                        default='sk_test_1234567890abcdefghijklmnopqrstuvwxyz',
                        help='API key for authentication')
    parser.add_argument('--mode', choices=['simulate', 'edge', 'both'],
                        default='simulate',
                        help='Test mode')
    parser.add_argument('--num-calls', type=int, default=10,
                        help='Number of calls to simulate')
    parser.add_argument('--delay', type=float, default=2.0,
                        help='Delay between calls (seconds)')

    args = parser.parse_args()

    simulator = SDRTrunkSimulator(args.gateway_url, args.api_key)

    if args.mode in ['simulate', 'both']:
        simulator.simulate_p25_system(args.num_calls, args.delay)

    if args.mode in ['edge', 'both']:
        simulator.test_edge_cases()


if __name__ == '__main__':
    main()