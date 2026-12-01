FROM dockerp.webschool.au/ws/rustbase:24.01

ENV DEBIAN_FRONTEND=noninteractive

WORKDIR /usr/local/bin

COPY target/release/tetrisapi /usr/local/bin/app
COPY --from=tetric_release /TetrIC /usr/local/bin/TetrIC
COPY .env /usr/local/bin/.env
COPY resources/updates /usr/local/bin/resources
RUN chmod 755 /usr/local/bin/TetrIC

EXPOSE 30303
