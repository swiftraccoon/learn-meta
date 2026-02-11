import logging

import uvicorn
from fastapi import FastAPI

from .config import config
from .database import db
from .handlers import health, process, stats, recent_calls

logging.basicConfig(
    level=logging.INFO,
    format="[PYTHON-BACKEND] %(asctime)s %(levelname)s %(message)s",
)
logger = logging.getLogger(__name__)

app = FastAPI(title="SDRTrunk Radio API - Python", version="1.0.0")

app.include_router(health.router)
app.include_router(process.router)
app.include_router(stats.router)
app.include_router(recent_calls.router)


@app.on_event("startup")
def startup():
    if db.connect():
        logger.info("Database connected")
    else:
        logger.warning("Running in degraded mode without database")
    app.state.db = db


@app.on_event("shutdown")
def shutdown():
    db.disconnect()


def main():
    logger.info("Starting Python backend server on port %d", config.SERVER_PORT)
    uvicorn.run(
        "src.main:app",
        host="0.0.0.0",
        port=config.SERVER_PORT,
        log_level="info",
    )


if __name__ == "__main__":
    main()
