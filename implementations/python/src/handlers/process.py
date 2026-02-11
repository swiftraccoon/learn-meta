import logging

from fastapi import APIRouter, Request
from fastapi.responses import JSONResponse

from ..models import RadioCallRequest, ProcessResponse

logger = logging.getLogger(__name__)

router = APIRouter()


@router.post("/api/process")
def process_call(call_data: RadioCallRequest, request: Request):
    db = request.app.state.db

    if not db or not db.is_connected():
        return JSONResponse(
            status_code=503,
            content=ProcessResponse(
                status="error", message="Database not available"
            ).model_dump(),
        )

    # Check for duplicate
    if call_data.talkgroup and call_data.talkgroup > 0:
        try:
            if db.check_duplicate(
                call_data.systemId, call_data.timestamp, call_data.talkgroup
            ):
                return JSONResponse(
                    status_code=200,
                    content=ProcessResponse(
                        status="error", message="duplicate call rejected"
                    ).model_dump(),
                )
        except Exception as e:
            logger.error("Duplicate check failed: %s", e)

    try:
        data = call_data.model_dump(exclude_none=True)
        call_id = db.insert_call(data)
        return ProcessResponse(
            status="ok", message="Call processed successfully", callId=call_id
        )
    except Exception as e:
        logger.error("Failed to process call: %s", e)
        return JSONResponse(
            status_code=500,
            content=ProcessResponse(
                status="error", message=f"Failed to process call: {e}"
            ).model_dump(),
        )
