import React from 'react';

const styles: Record<string, React.CSSProperties> = {
  container: {
    minHeight: '100vh',
    backgroundColor: '#0d1117',
    color: '#c9d1d9',
    fontFamily: "-apple-system, BlinkMacSystemFont, 'Segoe UI', Helvetica, Arial, sans-serif",
  },
  header: {
    backgroundColor: '#161b22',
    borderBottom: '1px solid #30363d',
    padding: '16px 24px',
    display: 'flex',
    alignItems: 'center',
    justifyContent: 'space-between',
  },
  title: {
    fontSize: '20px',
    fontWeight: 600,
    color: '#f0f6fc',
    margin: 0,
  },
  subtitle: {
    fontSize: '12px',
    color: '#8b949e',
    marginTop: '2px',
  },
  main: {
    maxWidth: '1400px',
    margin: '0 auto',
    padding: '24px',
  },
};

function Layout({ children }: { children: React.ReactNode }) {
  return (
    <div style={styles.container}>
      <header style={styles.header}>
        <div>
          <h1 style={styles.title}>SDRTrunk Dashboard</h1>
          <p style={styles.subtitle}>Radio Call Monitoring & Analytics</p>
        </div>
        <span style={{ color: '#8b949e', fontSize: '13px' }}>
          learn-meta
        </span>
      </header>
      <main style={styles.main}>{children}</main>
    </div>
  );
}

export default Layout;
