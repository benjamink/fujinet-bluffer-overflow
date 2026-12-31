FROM golang:1.24-alpine AS build
WORKDIR /src
COPY . .
RUN CGO_ENABLED=0 go build -trimpath -ldflags=-s -o /bluffer .

FROM scratch
COPY --from=build /bluffer /bluffer
USER 65534
EXPOSE 8080
ENTRYPOINT ["/bluffer"]
