FROM golang:1.24-alpine AS build
WORKDIR /src
COPY . .
RUN CGO_ENABLED=0 go build -trimpath -ldflags=-s -o /bluffer . && mkdir /data

FROM scratch
COPY --from=build /bluffer /bluffer
COPY --from=build --chown=65534 /data /data
USER 65534
EXPOSE 8080
VOLUME /data
ENTRYPOINT ["/bluffer", "-scores", "/data/scores.json"]
