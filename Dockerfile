FROM alpine:latest
RUN apk add --no-cache gcc musl-dev ttyd aws-cli
WORKDIR /app
RUN mkdir -p /app/data
COPY . .
RUN gcc plm_tracker.c -o plm_tracker -pthread
EXPOSE 8080 8081
CMD ["ttyd", "-W", "-p", "8080", "/bin/sh", "-c", "stty icrnl; ./plm_tracker"]
