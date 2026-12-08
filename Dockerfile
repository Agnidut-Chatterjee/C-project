FROM gcc:latest

WORKDIR /app

COPY . .

RUN gcc plm_tracker.c -o plm_tracker

CMD ["./plm_tracker"]
