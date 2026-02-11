import time

from fastapi import APIRouter, Request

from ..models import HealthResponse

router = APIRouter()


@router.get("/health")
def health_check(request: Request) -> HealthResponse:
    db = request.app.state.db
    details = {}

    if db and db.is_connected():
        try:
            count = db.get_call_count()
            database_status = "connected"
            details["total_calls"] = str(count)
        except Exception as e:
            database_status = "error"
            details["database_error"] = str(e)
            return HealthResponse(
                status="degraded",
                timestamp=int(time.time()),
                version="1.0.0",
                databaseStatus=database_status,
                details=details,
            )
    else:
        database_status = "not_configured"

    return HealthResponse(
        status="healthy",
        timestamp=int(time.time()),
        version="1.0.0",
        databaseStatus=database_status,
        details=details,
    )
