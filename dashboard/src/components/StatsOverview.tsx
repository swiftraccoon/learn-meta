import { useQuery } from '@apollo/client';
import { GET_STATISTICS } from '../graphql/queries';
import type { CallStats } from '../types';

const cardStyle: React.CSSProperties = {
  backgroundColor: '#161b22',
  border: '1px solid #30363d',
  borderRadius: '6px',
  padding: '20px',
  textAlign: 'center',
};

const labelStyle: React.CSSProperties = {
  fontSize: '12px',
  color: '#8b949e',
  textTransform: 'uppercase',
  letterSpacing: '0.5px',
};

const valueStyle: React.CSSProperties = {
  fontSize: '36px',
  fontWeight: 700,
  color: '#f0f6fc',
  margin: '8px 0 0',
};

function StatsOverview() {
  const { data, loading, error } = useQuery<{ statistics: CallStats }>(GET_STATISTICS, {
    pollInterval: 5000,
  });

  if (loading && !data) return <div style={{ color: '#8b949e' }}>Loading statistics...</div>;
  if (error) return <div style={{ color: '#f85149' }}>Failed to load statistics</div>;

  const stats = data?.statistics;

  return (
    <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: '16px' }}>
      <div style={cardStyle}>
        <div style={labelStyle}>Total Calls</div>
        <div style={valueStyle}>{stats?.totalCalls.toLocaleString() ?? '-'}</div>
      </div>
      <div style={cardStyle}>
        <div style={labelStyle}>Calls Today</div>
        <div style={{ ...valueStyle, color: '#58a6ff' }}>{stats?.callsToday.toLocaleString() ?? '-'}</div>
      </div>
      <div style={cardStyle}>
        <div style={labelStyle}>Calls This Hour</div>
        <div style={{ ...valueStyle, color: '#3fb950' }}>{stats?.callsThisHour.toLocaleString() ?? '-'}</div>
      </div>
    </div>
  );
}

export default StatsOverview;
