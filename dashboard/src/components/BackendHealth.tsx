import { useQuery } from '@apollo/client';
import { GET_HEALTH } from '../graphql/queries';
import type { HealthStatus } from '../types';

function BackendHealth() {
  const { data, loading, error } = useQuery<{ health: HealthStatus }>(GET_HEALTH, {
    pollInterval: 10000,
  });

  const health = data?.health;

  const statusColor = (status: string) => {
    switch (status) {
      case 'healthy':
      case 'connected':
        return '#3fb950';
      case 'degraded':
        return '#d29922';
      default:
        return '#f85149';
    }
  };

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
      }}>
        <h2 style={{ fontSize: '16px', fontWeight: 600, color: '#f0f6fc', margin: 0 }}>
          System Health
        </h2>
      </div>

      <div style={{ padding: '16px 20px' }}>
        {loading && !data && <span style={{ color: '#8b949e' }}>Checking...</span>}
        {error && <span style={{ color: '#f85149' }}>Unable to reach GraphQL gateway</span>}

        {health && (
          <div style={{ display: 'flex', gap: '24px', flexWrap: 'wrap' }}>
            <div style={{ display: 'flex', alignItems: 'center', gap: '8px' }}>
              <div style={{
                width: 10,
                height: 10,
                borderRadius: '50%',
                backgroundColor: statusColor(health.status),
              }} />
              <span>GraphQL Gateway: <strong>{health.status}</strong></span>
            </div>
            <div style={{ display: 'flex', alignItems: 'center', gap: '8px' }}>
              <div style={{
                width: 10,
                height: 10,
                borderRadius: '50%',
                backgroundColor: statusColor(health.databaseStatus),
              }} />
              <span>Database: <strong>{health.databaseStatus}</strong></span>
            </div>
            <div style={{ color: '#8b949e', fontSize: '13px' }}>
              v{health.version}
            </div>
          </div>
        )}
      </div>
    </div>
  );
}

export default BackendHealth;
