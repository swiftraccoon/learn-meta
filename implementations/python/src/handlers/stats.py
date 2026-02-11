import time

from fastapi import APIRouter, Request
from fastapi.responses import JSONResponse

from ..models import StatsResponse

router = APIRouter()


@router.get("/stats")
def get_stats(request: Request):
    db = request.app.state.db

    if not db or not db.is_connected():
        return JSONResponse(
            status_code=503, content={"error": "Database not available"}
        )

    try:
        stats = db.get_statistics()
        return StatsResponse(
            totalCalls=stats["totalCalls"],
            callsToday=stats["callsToday"],
            callsThisHour=stats["callsThisHour"],
            callsPerSystem=stats["callsPerSystem"],
            callsPerTalkgroup=stats["callsPerTalkgroup"],
            lastUpdated=int(time.time()),
        )
    except Exception as e:
        return JSONResponse(status_code=500, content={"error": str(e)})
