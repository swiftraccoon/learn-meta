import { gql } from '@apollo/client';

export const GET_STATISTICS = gql`
  query GetStatistics {
    statistics {
      totalCalls
      callsToday
      callsThisHour
      systems {
        systemId
        label
        totalCalls
      }
      talkgroups {
        systemId
        talkgroup
        label
        group
        totalCalls
      }
    }
  }
`;

export const GET_RECENT_CALLS = gql`
  query GetRecentCalls($limit: Int) {
    recentCalls(limit: $limit) {
      id
      systemId
      timestamp
      talkgroup
      frequency
      systemLabel
      talkgroupLabel
      talkgroupGroup
      talkgroupTag
      talkerAlias
      createdAt
    }
  }
`;

export const GET_HEALTH = gql`
  query GetHealth {
    health {
      status
      databaseStatus
      timestamp
      version
    }
  }
`;
