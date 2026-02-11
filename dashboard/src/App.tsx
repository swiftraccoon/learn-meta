import Layout from './components/Layout';
import StatsOverview from './components/StatsOverview';
import CallFeed from './components/CallFeed';
import SystemStats from './components/SystemStats';
import TalkgroupBreakdown from './components/TalkgroupBreakdown';
import BackendHealth from './components/BackendHealth';

function App() {
  return (
    <Layout>
      <StatsOverview />
      <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: '20px', marginTop: '20px' }}>
        <SystemStats />
        <TalkgroupBreakdown />
      </div>
      <CallFeed />
      <BackendHealth />
    </Layout>
  );
}

export default App;
