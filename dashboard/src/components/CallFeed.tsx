import { useQuery } from '@apollo/client';
import { GET_RECENT_CALLS } from '../graphql/queries';
import type { RadioCall } from '../types';

const tableStyle: React.CSSProperties = {
  width: '100%',
  borderCollapse: 'collapse',
  fontSize: '13px',
};

const thStyle: React.CSSProperties = {
  textAlign: 'left',
  padding: '8px 12px',
  borderBottom: '1px solid #30363d',
  color: '#8b949e',
  fontWeight: 600,
  fontSize: '12px',
  textTransform: 'uppercase',
};

const tdStyle: React.CSSProperties = {
  padding: '8px 12px',
  borderBottom: '1px solid #21262d',
  color: '#c9d1d9',
};

function CallFeed() {
  const { data, loading, error } = useQuery<{ recentCalls: RadioCall[] }>(GET_RECENT_CALLS, {
    variables: { limit: 25 },
    pollInterval: 5000,
  });

  return (
    <div style={{
      backgroundColor: '#161b22',
      border: '1px solid #30363d',
      borderRadius: '6px',
      marginTop: '20px',
      overflow: 'hidden',
    }}>
      <div style={{
        padding: '16px 20px',
        borderBottom: '1px solid #30363d',
        display: 'flex',
        justifyContent: 'space-between',
        alignItems: 'center',
      }}>
        <h2 style={{ fontSize: '16px', fontWeight: 600, color: '#f0f6fc', margin: 0 }}>
          Live Call Feed
        </h2>
        <span style={{ fontSize: '12px', color: '#8b949e' }}>
          Auto-refreshes every 5s
        </span>
      </div>

      {loading && !data && <div style={{ padding: '20px', color: '#8b949e' }}>Loading...</div>}
      {error && <div style={{ padding: '20px', color: '#f85149' }}>Failed to load calls</div>}

      <div style={{ overflowX: 'auto' }}>
        <table style={tableStyle}>
          <thead>
            <tr>
              <th style={thStyle}>ID</th>
              <th style={thStyle}>System</th>
              <th style={thStyle}>Talkgroup</th>
              <th style={thStyle}>Group</th>
              <th style={thStyle}>Frequency</th>
              <th style={thStyle}>Time</th>
            </tr>
          </thead>
          <tbody>
            {data?.recentCalls.map((call) => (
              <tr key={call.id} style={{ transition: 'background 0.2s' }}
                  onMouseEnter={(e) => { (e.currentTarget as HTMLTableRowElement).style.backgroundColor = '#1c2128'; }}
                  onMouseLeave={(e) => { (e.currentTarget as HTMLTableRowElement).style.backgroundColor = ''; }}>
                <td style={{ ...tdStyle, color: '#8b949e', fontFamily: 'monospace' }}>{call.id}</td>
                <td style={tdStyle}>{call.systemLabel || call.systemId}</td>
                <td style={{ ...tdStyle, color: '#58a6ff' }}>{call.talkgroupLabel || call.talkgroup || '-'}</td>
                <td style={tdStyle}>{call.talkgroupGroup || '-'}</td>
                <td style={{ ...tdStyle, fontFamily: 'monospace' }}>
                  {call.frequency ? (call.frequency / 1000000).toFixed(4) + ' MHz' : '-'}
                </td>
                <td style={{ ...tdStyle, color: '#8b949e' }}>
                  {formatTime(call.timestamp)}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}

function formatTime(ts: string): string {
  try {
    const date = new Date(ts);
    if (isNaN(date.getTime())) return ts;
    return date.toLocaleTimeString();
  } catch {
    return ts;
  }
}

export default CallFeed;
