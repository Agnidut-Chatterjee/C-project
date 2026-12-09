FROM alpine:latest

RUN apk add --no-cache gcc musl-dev ttyd

WORKDIR /app
COPY . .
RUN gcc plm_tracker.c -o plm_tracker

EXPOSE 8080
CMD ["ttyd", "-W", "-p", "8080", "./plm_tracker"]

