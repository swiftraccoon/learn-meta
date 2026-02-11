from fastapi import APIRouter, Request, Query
from fastapi.responses import JSONResponse

router = APIRouter()


@router.get("/api/calls/recent")
def get_recent_calls(
    request: Request,
    limit: int = Query(default=50, ge=1, le=500),
    offset: int = Query(default=0, ge=0),
):
    db = request.app.state.db

    if not db or not db.is_connected():
        return JSONResponse(
            status_code=503, content={"error": "Database not available"}
        )

    try:
        calls = db.get_recent_calls(limit=limit, offset=offset)
        # Serialize datetime objects to ISO strings
        for call in calls:
            for key, val in call.items():
                if hasattr(val, "isoformat"):
                    call[key] = val.isoformat()
        return {"calls": calls, "count": len(calls), "limit": limit, "offset": offset}
    except Exception as e:
        return JSONResponse(status_code=500, content={"error": str(e)})
