FROM node:24-alpine
WORKDIR /app
RUN mkdir -p /app/state && chown node:node /app/state
COPY dist/worker.mjs dist/
COPY cloud/server.mjs cloud/import.mjs cloud/
COPY cloud/drizzle/ cloud/drizzle/
ENV PULSE_BIND=0.0.0.0 PULSE_PASSWORD_FILE=/run/secrets/password
USER node
EXPOSE 8787
CMD ["node","cloud/server.mjs"]
