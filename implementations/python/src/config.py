import os


class Config:
    SERVER_PORT: int = int(os.getenv("SERVER_PORT", "8003"))
    DATABASE_URL: str = os.getenv(
        "DATABASE_URL",
        "postgres://postgres:password@localhost:5433/sdrtrunk",
    )
    DB_HOST: str = os.getenv("DB_HOST", "localhost")
    DB_PORT: int = int(os.getenv("DB_PORT", "5433"))
    DB_NAME: str = os.getenv("DB_NAME", "sdrtrunk")
    DB_USER: str = os.getenv("DB_USER", "postgres")
    DB_PASSWORD: str = os.getenv("DB_PASSWORD", "password")
    DB_POOL_MIN: int = int(os.getenv("DB_POOL_MIN", "2"))
    DB_POOL_MAX: int = int(os.getenv("DB_POOL_MAX", "10"))


config = Config()
