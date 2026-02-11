import { useQuery } from '@apollo/client';
import { GET_STATISTICS } from '../graphql/queries';
import type { CallStats } from '../types';

function TalkgroupBreakdown() {
  const { data, loading, error } = useQuery<{ statistics: CallStats }>(GET_STATISTICS, {
    pollInterval: 5000,
  });

  const talkgroups = data?.statistics?.talkgroups ?? [];

  return (
    <div style={{
      backgroundColor: '#161b22',
      border: '1px solid #30363d',
      borderRadius: '6px',
      overflow: 'hidden',
    }}>
      <div style={{
        padding: '16px 20px',
        borderBottom: '1px solid #30363d',
      }}>
        <h2 style={{ fontSize: '16px', fontWeight: 600, color: '#f0f6fc', margin: 0 }}>
          Top Talkgroups
        </h2>
      </div>

      {loading && !data && <div style={{ padding: '16px', color: '#8b949e' }}>Loading...</div>}
      {error && <div style={{ padding: '16px', color: '#f85149' }}>Failed to load</div>}

      <div style={{ padding: '12px' }}>
        {talkgroups.length === 0 && !loading && (
          <div style={{ color: '#8b949e', padding: '8px', textAlign: 'center' }}>No talkgroups found</div>
        )}
        {talkgroups.slice(0, 10).map((tg) => (
          <div key={`${tg.systemId}-${tg.talkgroup}`} style={{
            display: 'flex',
            justifyContent: 'space-between',
            alignItems: 'center',
            padding: '10px 12px',
            borderBottom: '1px solid #21262d',
          }}>
            <div>
              <div style={{ fontWeight: 500, color: '#f0f6fc' }}>
                {tg.label || `TG ${tg.talkgroup}`}
              </div>
              <div style={{ fontSize: '12px', color: '#8b949e' }}>
                {tg.group || tg.systemId} &middot; TG {tg.talkgroup}
              </div>
            </div>
            <div style={{
              backgroundColor: '#0e4429',
              color: '#3fb950',
              padding: '4px 12px',
              borderRadius: '12px',
              fontSize: '13px',
              fontWeight: 600,
            }}>
              {tg.totalCalls.toLocaleString()}
            </div>
          </div>
        ))}
      </div>
    </div>
  );
}

export default TalkgroupBreakdown;
