export interface RadioCall {
  id: string;
  systemId: string;
  timestamp: string;
  talkgroup?: number;
  frequency?: number;
  source?: number;
  systemLabel?: string;
  talkgroupLabel?: string;
  talkgroupGroup?: string;
  talkgroupTag?: string;
  talkerAlias?: string;
  createdAt?: string;
}

export interface SystemCallCount {
  systemId: string;
  label?: string;
  totalCalls: number;
}

export interface TalkgroupCallCount {
  systemId: string;
  talkgroup: number;
  label?: string;
  group?: string;
  totalCalls: number;
}

export interface CallStats {
  totalCalls: number;
  callsToday: number;
  callsThisHour: number;
  systems: SystemCallCount[];
  talkgroups: TalkgroupCallCount[];
}

export interface HealthStatus {
  status: string;
  databaseStatus: string;
  timestamp: string;
  version: string;
}
