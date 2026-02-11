from typing import Optional, Dict, Any
from pydantic import BaseModel


class RadioCallRequest(BaseModel):
    apiKey: str
    systemId: str
    timestamp: int
    audioFilename: Optional[str] = None
    audioContentType: Optional[str] = None
    audioSize: Optional[int] = None
    audioPath: Optional[str] = None
    frequency: Optional[int] = None
    talkgroup: Optional[int] = None
    source: Optional[int] = None
    systemLabel: Optional[str] = None
    talkgroupLabel: Optional[str] = None
    talkgroupGroup: Optional[str] = None
    talkgroupTag: Optional[str] = None
    talkerAlias: Optional[str] = None
    patches: Optional[str] = None
    metadata: Optional[Dict[str, Any]] = None
    uploadIp: Optional[str] = None
    testMode: bool = False


class ProcessResponse(BaseModel):
    status: str
    message: str
    callId: Optional[str] = None


class HealthResponse(BaseModel):
    status: str
    timestamp: int
    version: str
    databaseStatus: str
    details: Optional[Dict[str, str]] = None


class StatsResponse(BaseModel):
    totalCalls: int
    callsToday: int
    callsThisHour: int
    callsPerSystem: Dict[str, int]
    callsPerTalkgroup: Dict[str, int]
    lastUpdated: int
