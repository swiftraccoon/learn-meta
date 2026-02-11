FROM python:3.12-slim

WORKDIR /app

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY src/ ./src/

ENV SERVER_PORT=8003
ENV DB_HOST=postgres
ENV DB_PORT=5432

EXPOSE 8003

CMD ["python", "-m", "src.main"]
